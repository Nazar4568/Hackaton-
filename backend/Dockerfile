# Build from the repo root: docker build -f backend/Dockerfile .
# Pass --build-arg INSTALL_VISION=true to include local vision models (CPU PyTorch).
FROM python:3.11-slim
ARG INSTALL_VISION=false
WORKDIR /app
# Dependencies first, with an empty package, so a code change does not reinstall PyTorch.
COPY backend/pyproject.toml .
RUN mkdir app && touch app/__init__.py && \
    if [ "$INSTALL_VISION" = "true" ]; then \
      apt-get update && apt-get install -y --no-install-recommends git libglib2.0-0 libgl1 && rm -rf /var/lib/apt/lists/* && \
      pip install --no-cache-dir --index-url https://download.pytorch.org/whl/cpu torch torchvision && \
      pip install --no-cache-dir ".[vision]"; \
    else \
      pip install --no-cache-dir .; \
    fi && \
    pip uninstall -y campus-backend && rm -rf app build *.egg-info
# The code runs from /app (uvicorn imports app.main from the working directory).
COPY backend/app ./app
COPY shared /shared
ENV ROOMS_FILE=/shared/rooms.json
EXPOSE 8000
CMD ["uvicorn", "app.main:app", "--host", "0.0.0.0", "--port", "8000"]
