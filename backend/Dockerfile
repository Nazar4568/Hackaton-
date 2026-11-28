# Build from the repo root: docker build -f backend/Dockerfile .
FROM python:3.11-slim
WORKDIR /app
COPY backend/pyproject.toml .
COPY backend/app ./app
RUN pip install --no-cache-dir .
COPY shared /shared
ENV ROOMS_FILE=/shared/rooms.json
EXPOSE 8000
CMD ["uvicorn", "app.main:app", "--host", "0.0.0.0", "--port", "8000"]
