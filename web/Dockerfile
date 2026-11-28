# Build from the repo root: docker build -f web/Dockerfile .
# The backend URL is baked into the bundle at build time (VITE_API_URL).
FROM node:22-alpine AS build
WORKDIR /repo/web
COPY web/package.json web/package-lock.json ./
RUN npm ci
COPY shared /repo/shared
COPY web ./
ARG VITE_API_URL=http://localhost:8000
ENV VITE_API_URL=$VITE_API_URL
RUN npm run build

FROM nginx:1.27-alpine
COPY --from=build /repo/web/dist /usr/share/nginx/html
EXPOSE 80
