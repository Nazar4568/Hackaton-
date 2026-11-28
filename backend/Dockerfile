# Build from the repo root: docker build -f backend/Dockerfile .
# Pass --build-arg INSTALL_VISION=true to include local vision models (CPU PyTorch).
FROM python:3.11-slim
ARG INSTALL_VISION=false
WORKDIR /app
COPY backend/pyproject.toml .
COPY backend/app ./app
RUN if [ "$INSTALL_VISION" = "true" ]; then \
      apt-get update && apt-get install -y --no-install-recommends git libglib2.0-0 libgl1 && rm -rf /var/lib/apt/lists/* && \
      pip install --no-cache-dir --index-url https://download.pytorch.org/whl/cpu torch torchvision && \
      pip install --no-cache-dir ".[vision]"; \
    else \
      pip install --no-cache-dir .; \
    fi
COPY shared /shared
ENV ROOMS_FILE=/shared/rooms.json
EXPOSE 8000
CMD ["uvicorn", "app.main:app", "--host", "0.0.0.0", "--port", "8000"]
