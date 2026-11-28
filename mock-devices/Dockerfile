# Build from the repo root: docker build -f mock-devices/Dockerfile .
FROM python:3.11-slim
WORKDIR /app
COPY mock-devices/requirements.txt .
RUN pip install --no-cache-dir -r requirements.txt
COPY mock-devices/mock.py mock-devices/devices.json ./
COPY mock-devices/photos ./photos
ENV PYTHONUNBUFFERED=1
EXPOSE 8090
CMD ["python", "mock.py"]
