"""
Huffman compression service.

A thin HTTP layer over the C++ tools hencode/hdecode. It receives a file, runs it
through the binary (with a size and time limit), stores the result in S3, records
the job in DynamoDB, emits a couple of CloudWatch metrics, and returns a temporary
download link. It does not reimplement Huffman, it just runs the binaries.

The DynamoDB/CloudWatch bits are optional: if their env vars aren't set the app
still runs without them, so a plain local "uvicorn main:app" works with no AWS.
"""

import json
import os
import secrets
import subprocess
import tempfile
import threading
import time
import uuid
from datetime import datetime, timezone

import boto3
from botocore.config import Config
from botocore.exceptions import BotoCoreError, ClientError
from fastapi import FastAPI, UploadFile, File, HTTPException, Depends, status, BackgroundTasks
from fastapi.responses import JSONResponse, HTMLResponse, RedirectResponse
from fastapi.security import HTTPBasic, HTTPBasicCredentials
from fastapi.staticfiles import StaticFiles

# --- Configuration (read from environment variables) -----------------------
# These are set in the Dockerfile / App Runner config, never hard-coded.
S3_BUCKET = os.environ.get("S3_BUCKET", "")
AWS_REGION = os.environ.get("AWS_REGION", "eu-central-1")
# How long a generated download link stays valid, in seconds (default 1 hour).
LINK_TTL = int(os.environ.get("DOWNLOAD_LINK_TTL", "3600"))
# Reject uploads bigger than this so one request can't exhaust memory/disk.
MAX_UPLOAD_BYTES = int(os.environ.get("MAX_UPLOAD_BYTES", str(10 * 1024 * 1024)))
# Reject a result whose OUTPUT exceeds this, before storing it. Decompression
# can amplify a small .huf into a much larger file ("decompression bomb"); the
# input cap alone doesn't bound the output.
MAX_OUTPUT_BYTES = int(os.environ.get("MAX_OUTPUT_BYTES", str(64 * 1024 * 1024)))
# Kill a compression that runs longer than this many seconds (a bad/crafted
# input must never hang a worker forever).
TOOL_TIMEOUT_SEC = int(os.environ.get("TOOL_TIMEOUT_SEC", "30"))
# The C++ work is CPU-bound; admitting more concurrent runs than the box can
# execute just thrashes. Cap it and fast-fail the overflow with 429.
MAX_CONCURRENCY = int(os.environ.get("MAX_CONCURRENCY", "4"))
_run_slot = threading.Semaphore(MAX_CONCURRENCY)

# Optional features. Empty value = feature off.
DDB_TABLE = os.environ.get("DDB_TABLE", "")          # DynamoDB job-history table
METRICS_NAMESPACE = os.environ.get("METRICS_NAMESPACE", "")  # CloudWatch metrics namespace

# Credentials that protect the /history operator endpoint. If either is unset
# the endpoint fails CLOSED (refuses to serve) rather than exposing every
# user's job metadata to anonymous visitors.
HISTORY_USER = os.environ.get("HISTORY_USER", "")
HISTORY_PASSWORD = os.environ.get("HISTORY_PASSWORD", "")

# Paths to the compiled C++ tools inside the container.
HENCODE = os.environ.get("HENCODE_PATH", "/usr/local/bin/hencode")
HDECODE = os.environ.get("HDECODE_PATH", "/usr/local/bin/hdecode")

# AWS clients. Credentials come from the App Runner instance role.
# Bounded timeouts/retries so a slow AWS call can't hang a worker (boto3 default is ~60s).
_aws_cfg = Config(connect_timeout=5, read_timeout=15, retries={"max_attempts": 3, "mode": "standard"})
# Pin the regional S3 endpoint. Otherwise presigned URLs get signed against the global
# endpoint and a non-us-east-1 bucket returns TemporaryRedirect, which breaks downloads.
_s3_cfg = _aws_cfg.merge(Config(signature_version="s3v4"))
s3 = boto3.client("s3", region_name=AWS_REGION,
                  endpoint_url=f"https://s3.{AWS_REGION}.amazonaws.com", config=_s3_cfg)
_ddb_table = (boto3.resource("dynamodb", region_name=AWS_REGION, config=_aws_cfg).Table(DDB_TABLE)
              if DDB_TABLE else None)
_cw = boto3.client("cloudwatch", region_name=AWS_REGION, config=_aws_cfg) if METRICS_NAMESPACE else None

app = FastAPI(title="Huffman Compression Service")
_basic = HTTPBasic()

# The operator history page, loaded once at startup. It lives outside static/ so the
# public file mount can't serve it; it's only reachable through the authed /admin route.
try:
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "admin.html"), encoding="utf-8") as _f:
        _ADMIN_HTML = _f.read()
except OSError:
    _ADMIN_HTML = "<h1>History UI unavailable</h1>"


def require_history_auth(creds: HTTPBasicCredentials = Depends(_basic)):
    """HTTP Basic auth for the operator endpoints.

    Fails closed (503) if no password is configured, and uses a constant-time
    compare so the check doesn't leak the password via timing.
    """
    if not (HISTORY_USER and HISTORY_PASSWORD):
        raise HTTPException(
            status_code=status.HTTP_503_SERVICE_UNAVAILABLE,
            detail="History endpoint is not configured.",
        )
    user_ok = secrets.compare_digest(creds.username, HISTORY_USER)
    pass_ok = secrets.compare_digest(creds.password, HISTORY_PASSWORD)
    if not (user_ok and pass_ok):
        raise HTTPException(
            status_code=status.HTTP_401_UNAUTHORIZED,
            detail="Invalid credentials.",
            headers={"WWW-Authenticate": "Basic"},
        )
    return creds.username


def log(event: str, **fields):
    """Emit one structured (JSON) log line to stdout.

    App Runner forwards stdout to CloudWatch Logs automatically, so structured
    lines mean we can search/aggregate later instead of grepping prose.
    """
    print(json.dumps({"event": event, **fields}), flush=True)


def _save_upload_capped(upload: UploadFile, dest_path: str) -> int:
    """Stream the upload to disk, aborting if it exceeds MAX_UPLOAD_BYTES.

    We copy in chunks (never holding the whole file in memory) and stop the
    moment the limit is crossed, so an oversized upload is cheap to reject.
    Returns the number of bytes written.
    """
    total = 0
    with open(dest_path, "wb") as out:
        while True:
            chunk = upload.file.read(1024 * 1024)  # 1 MB at a time
            if not chunk:
                break
            total += len(chunk)
            if total > MAX_UPLOAD_BYTES:
                raise HTTPException(
                    status_code=413,
                    detail=f"File too large (limit is {MAX_UPLOAD_BYTES} bytes).",
                )
            out.write(chunk)
    return total


def _run_tool(tool: str, input_path: str, output_path: str) -> str:
    """Run one of the C++ tools and return its stats output.

    - 429 if the server is already running its max concurrent jobs (the work is
      CPU-bound; queueing more just thrashes).
    - 504 if the tool runs past the timeout.
    - 422 if the tool rejects the input (e.g. a corrupt/non-.huf upload), which is
      a client error, not a server fault. The real stderr is logged, not returned,
      so we don't leak internal paths or tool internals.
    """
    if not _run_slot.acquire(timeout=2):
        raise HTTPException(status_code=429, detail="Server busy, please retry shortly.")
    try:
        result = subprocess.run(
            [tool, "-i", input_path, "-o", output_path, "-s"],
            capture_output=True,
            text=True,
            timeout=TOOL_TIMEOUT_SEC,
        )
    except subprocess.TimeoutExpired:
        raise HTTPException(
            status_code=504,
            detail=f"Processing timed out after {TOOL_TIMEOUT_SEC}s.",
        )
    finally:
        _run_slot.release()
    if result.returncode != 0:
        # Log the real error server-side; return a generic message to the client.
        log("tool_failed", tool=os.path.basename(tool), returncode=result.returncode,
            stderr=result.stderr.strip()[:500])
        raise HTTPException(
            status_code=422,
            detail="Could not process the file; it may be invalid or corrupt.",
        )
    # The tools print statistics to stderr; pass them back for display.
    return result.stderr.strip()


def _record_job(job: dict):
    """Best-effort write of one job record to DynamoDB. Never fails the request."""
    if _ddb_table is None:
        return
    try:
        _ddb_table.put_item(Item=job)
    except (BotoCoreError, ClientError) as exc:
        log("ddb_write_failed", error=str(exc))


def _emit_metrics(operation: str, ratio_pct: float, processing_ms: float):
    """Best-effort CloudWatch custom metrics. Never fails the request."""
    if _cw is None:
        return
    try:
        _cw.put_metric_data(
            Namespace=METRICS_NAMESPACE,
            MetricData=[
                {"MetricName": "CompressionRatio", "Value": ratio_pct, "Unit": "Percent",
                 "Dimensions": [{"Name": "Operation", "Value": operation}]},
                {"MetricName": "ProcessingMs", "Value": processing_ms, "Unit": "Milliseconds",
                 "Dimensions": [{"Name": "Operation", "Value": operation}]},
            ],
        )
    except (BotoCoreError, ClientError) as exc:
        log("metric_emit_failed", error=str(exc))


def _process(upload: UploadFile, operation: str, tool: str, out_suffix: str,
             background: BackgroundTasks):
    """Shared logic for both compress and decompress endpoints."""
    if not S3_BUCKET:
        raise HTTPException(
            status_code=500,
            detail="Server is missing its S3_BUCKET configuration.",
        )

    job_id = uuid.uuid4().hex

    # Work in a temp directory that is cleaned up automatically.
    with tempfile.TemporaryDirectory() as workdir:
        in_path = os.path.join(workdir, "input")
        out_path = os.path.join(workdir, "output")

        in_size = _save_upload_capped(upload, in_path)

        started = time.monotonic()
        stats = _run_tool(tool, in_path, out_path)
        processing_ms = (time.monotonic() - started) * 1000.0

        out_size = os.path.getsize(out_path)

        # Refuse to store an output that amplified past the ceiling (a small
        # crafted .huf can decompress into something huge (a "decompression bomb").
        if out_size > MAX_OUTPUT_BYTES:
            log("output_too_large", job_id=job_id, operation=operation, out_size=out_size)
            raise HTTPException(
                status_code=413,
                detail="Result is too large to store.",
            )

        # Build a unique key so concurrent uploads never collide.
        key = f"results/{job_id}{out_suffix}"
        s3.upload_file(out_path, S3_BUCKET, key)

        # A presigned URL lets the user download directly from S3 without
        # the file passing back through our server.
        download_url = s3.generate_presigned_url(
            "get_object",
            Params={"Bucket": S3_BUCKET, "Key": key},
            ExpiresIn=LINK_TTL,
        )

    # ratio = how much smaller the output is than the input (can be negative
    # for tiny inputs, where the Huffman table costs more than it saves).
    ratio_pct = round((1 - out_size / in_size) * 100, 1) if in_size else 0.0
    created_at = datetime.now(timezone.utc).isoformat()

    # Tier-2 side effects run AFTER the response is sent (FastAPI background
    # tasks) so the user isn't waiting on DynamoDB/CloudWatch round-trips. Both
    # are best-effort and no-ops if unconfigured.
    background.add_task(_record_job, {
        "job_id": job_id,
        "ts": int(time.time()),          # epoch seconds, used to sort history
        "created_at": created_at,
        "operation": operation,
        "input_bytes": in_size,
        "output_bytes": out_size,
        "ratio_pct": str(ratio_pct),     # stored as string to avoid Decimal fuss
        "stored_as": key,
    })
    background.add_task(_emit_metrics, operation, float(ratio_pct), processing_ms)
    log("job_done", job_id=job_id, operation=operation, input_bytes=in_size,
        output_bytes=out_size, ratio_pct=ratio_pct, processing_ms=round(processing_ms, 1))

    return JSONResponse({
        "ok": True,
        "job_id": job_id,
        "stored_as": key,
        "input_bytes": in_size,
        "output_bytes": out_size,
        "ratio_pct": ratio_pct,
        "stats": stats,
        "download_url": download_url,
    })


@app.get("/health")
def health():
    """Liveness check. App Runner polls this to know the app is up."""
    return {"status": "ok"}


@app.post("/compress")
def compress(background: BackgroundTasks, file: UploadFile = File(...)):
    """Compress an uploaded file into a .huf archive stored in S3."""
    return _process(file, "compress", HENCODE, ".huf", background)


@app.post("/decompress")
def decompress(background: BackgroundTasks, file: UploadFile = File(...)):
    """Decompress an uploaded .huf archive back to the original bytes."""
    # Output keeps a neutral .out suffix, since a decompressed file is not
    # necessarily text, so we don't pretend it is by calling it .txt.
    return _process(file, "decompress", HDECODE, ".out", background)


@app.get("/history")
def history(limit: int = 20, _user: str = Depends(require_history_auth)):
    """Return the most recent jobs from DynamoDB (newest first).

    Protected by HTTP Basic (see require_history_auth) because it exposes other
    users' job metadata. Operator-only; the public page does not call it.

    Uses a small Scan + in-Python sort, which is fine at PoC volume. At real
    scale you'd add a sort-key/GSI and Query instead of Scan.
    """
    if _ddb_table is None:
        return {"enabled": False, "jobs": []}
    try:
        items = _ddb_table.scan(Limit=200).get("Items", [])
    except (BotoCoreError, ClientError) as exc:
        log("ddb_scan_failed", error=str(exc))
        raise HTTPException(status_code=500, detail="Could not read job history.")
    items.sort(key=lambda it: it.get("ts", 0), reverse=True)
    return {"enabled": True, "jobs": items[:limit]}


@app.get("/admin", response_class=HTMLResponse)
def admin(_user: str = Depends(require_history_auth)):
    """Operator history page. Behind the same Basic auth as /history, served as
    a top-level route so the browser shows the login prompt reliably; the page's
    own /history fetch and /result links then reuse the cached credentials."""
    return HTMLResponse(_ADMIN_HTML)


@app.get("/result/{job_id}")
def get_result(job_id: str, _user: str = Depends(require_history_auth)):
    """Re-issue a fresh presigned download link for a past job's result.

    Looks the job up by primary key (no Scan) and redirects to a short-lived S3
    URL with an attachment disposition. Operator-only. 404 if the job is unknown;
    the S3 object itself 404s once it has aged past the 7-day lifecycle.
    """
    if _ddb_table is None:
        raise HTTPException(status_code=503, detail="History is not configured.")
    try:
        item = _ddb_table.get_item(Key={"job_id": job_id}).get("Item")
    except (BotoCoreError, ClientError) as exc:
        log("result_lookup_failed", job_id=job_id, error=str(exc))
        raise HTTPException(status_code=500, detail="Lookup failed.")
    if not item or "stored_as" not in item:
        raise HTTPException(status_code=404, detail="Unknown job.")
    key = item["stored_as"]
    filename = key.rsplit("/", 1)[-1]
    url = s3.generate_presigned_url(
        "get_object",
        Params={"Bucket": S3_BUCKET, "Key": key,
                "ResponseContentDisposition": f'attachment; filename="{filename}"'},
        ExpiresIn=LINK_TTL,
    )
    return RedirectResponse(url)


# Serve the minimal frontend (index.html) at the root URL.
app.mount("/", StaticFiles(directory="static", html=True), name="static")
