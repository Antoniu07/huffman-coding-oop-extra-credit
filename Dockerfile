# =============================================================================
# STAGE 1 — build the C++ compression tools
# -----------------------------------------------------------------------------
# This stage has the full C++ toolchain (compiler, build tools). It compiles
# the two binaries and then is thrown away — none of these heavy build tools
# end up in the final image.
# =============================================================================
FROM gcc:13 AS build

WORKDIR /src

# Copy only the C++ source needed to compile the two tools.
COPY *.cpp *.h ./

# Compile the encoder and decoder directly with g++ (C++20).
# -O2 turns on optimisation; the result is two standalone executables.
RUN g++ -std=c++20 -O2 -o hencode \
        hencode.cpp node.cpp code.cpp huffman.cpp io.cpp \
 && g++ -std=c++20 -O2 -o hdecode \
        hdecode.cpp node.cpp code.cpp huffman.cpp io.cpp


# =============================================================================
# STAGE 2 — the runtime image that actually gets shipped
# -----------------------------------------------------------------------------
# Starts from a small Python image. We copy in ONLY the compiled binaries from
# stage 1 plus the Python web wrapper. No compiler, no C++ source — so the
# image stays small and has a smaller attack surface.
# =============================================================================
FROM python:3.12-slim AS runtime

WORKDIR /app

# Bring the two compiled tools over from the build stage and put them on PATH.
COPY --from=build /src/hencode /usr/local/bin/hencode
COPY --from=build /src/hdecode /usr/local/bin/hdecode

# Install the Python dependencies for the web wrapper.
COPY app/requirements.txt .
RUN pip install --no-cache-dir -r requirements.txt

# Copy the web application (FastAPI wrapper + static frontend).
COPY app/ .

# Run as a non-root user. If the app is ever exploited, the attacker lands as
# an unprivileged user instead of root — a cheap, standard hardening step.
RUN useradd --create-home --uid 10001 appuser \
 && chown -R appuser:appuser /app
USER appuser

# App Runner sends traffic to port 8080 by default; we match that.
EXPOSE 8080

# Run a basic check so the container is marked unhealthy if the app dies.
HEALTHCHECK --interval=30s --timeout=3s --start-period=5s \
  CMD python -c "import urllib.request; urllib.request.urlopen('http://localhost:8080/health')" || exit 1

# Start the web server. uvicorn serves the FastAPI app on all interfaces.
CMD ["uvicorn", "main:app", "--host", "0.0.0.0", "--port", "8080"]
