# Huffman Compression Service

A small web service around my C++ Huffman compression tool. You upload a file, it gets
compressed (or decompressed) by the C++ program, and you get back a download link. It runs
on AWS.

The original project is two command-line programs, `hencode` and `hdecode`, that compress a
file into a `.huf` and back. This repo wraps them in a web app and deploys them so they run
in the cloud instead of just on my machine.

## How it works

```
Browser  ->  FastAPI app (Python)  ->  hencode / hdecode (C++)  ->  Amazon S3
```

The Python app receives the upload, runs the C++ binary on it, stores the result in S3, and
returns a temporary download link. The Python doesn't reimplement Huffman, it just runs the
compiled binaries. A record of each job goes in DynamoDB, and logs/metrics go to CloudWatch.

The whole thing runs as a container on AWS App Runner, which gives it a public HTTPS URL.

## Running it locally

```bash
docker build -t huffman-service .
docker run --rm -p 8080:8080 \
  -e HISTORY_USER=operator -e HISTORY_PASSWORD=changeme \
  huffman-service
# open http://localhost:8080
```

Without S3 config the page and `/health` work, but `/compress` returns an error since it
needs a bucket to store results. The DynamoDB and CloudWatch features turn themselves off if
their env vars aren't set.

To just compile and test the C++:

```bash
g++ -std=c++20 -O2 -o hencode hencode.cpp node.cpp code.cpp huffman.cpp io.cpp
g++ -std=c++20 -O2 -o hdecode hdecode.cpp node.cpp code.cpp huffman.cpp io.cpp
./hencode -i samples/big_test.txt -o out.huf -s
./hdecode -i out.huf -o back.txt
diff samples/big_test.txt back.txt
```

## Endpoints

| Method + path | Auth | What it does |
|---|---|---|
| `GET /` | none | Web page |
| `GET /health` | none | Health check |
| `POST /compress` | none | Compress an upload, returns a download link |
| `POST /decompress` | none | Decompress a `.huf`, returns a download link |
| `GET /history` | basic | Recent jobs, operator only |
| `GET /admin` | basic | History page with download buttons |
| `GET /result/{job_id}` | basic | A fresh download link for an old job |

Status codes: 200 ok, 307 download redirect, 401 auth required, 404 unknown job,
413 file too large, 422 bad/corrupt input, 429 busy, 500 server error, 503 not configured,
504 timeout.

## How it's built and deployed

- Packaged with a multi-stage Dockerfile: the first stage compiles the C++ with gcc, the
  second stage is a small Python image that only carries the two binaries and the web app.
  It runs as a non-root user.
- The image is pushed to Amazon ECR and run on AWS App Runner.
- Results are stored in Amazon S3 and handed out as time-limited presigned URLs, so files
  download straight from S3 instead of going back through the app.
- Job history is in DynamoDB. The `/history` password lives in AWS SSM Parameter Store, not
  in the code.
- App Runner uses an IAM role for its AWS access, so there are no long-lived keys stored
  anywhere.
- GitHub Actions runs a compile + round-trip test on every push.

AWS services used: App Runner, ECR, S3, DynamoDB, SSM Parameter Store, CloudWatch, IAM.
Region is eu-central-1.

One thing I ran into: I build on an Apple Silicon (arm64) Mac, but App Runner runs on amd64,
so the first deploy failed with an `exec format error` until I built the image with
`docker buildx --platform linux/amd64`.

## Notes and limitations

This is a proof of concept, not a production service.

- The instance is small (0.25 vCPU), so it really handles about one compression at a time.
- `/history` uses a DynamoDB scan, which is fine at this size but would need a proper index
  (a sort key or GSI) to scale.
- `/compress` and `/decompress` are public. They're bounded by an upload-size cap, a timeout,
  an output-size cap, and a concurrency limit, but they aren't authenticated.
- The decoder validates its input so a malformed `.huf` returns a clean error instead of
  crashing.
- There's no Terraform yet, the infrastructure was set up by hand.
