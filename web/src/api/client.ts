// HTTP client for the backend. Every call carries the demo user in X-User-Id (API.md section 1).

export const API_URL: string = (import.meta.env.VITE_API_URL ?? 'http://localhost:8000').replace(/\/$/, '');

export class ApiError extends Error {
  constructor(
    public status: number,
    public code: string,
    message: string,
  ) {
    super(message);
  }
}

/** The backend could not be reached at all. */
export class NetworkError extends Error {}

let currentUserId: string | null = null;

export function setApiUser(id: string | null) {
  currentUserId = id;
}

function headers(json: boolean): Record<string, string> {
  const h: Record<string, string> = {};
  if (currentUserId) h['X-User-Id'] = currentUserId;
  if (json) h['Content-Type'] = 'application/json';
  return h;
}

export async function request<T>(method: string, path: string, body?: unknown): Promise<T> {
  let res: Response;
  try {
    res = await fetch(`${API_URL}${path}`, {
      method,
      headers: headers(body !== undefined),
      body: body === undefined ? undefined : JSON.stringify(body),
    });
  } catch {
    throw new NetworkError(`${method} ${path} failed`);
  }
  const data = await res.json().catch(() => null);
  if (!res.ok) {
    throw new ApiError(res.status, data?.error?.code ?? 'error', data?.error?.message ?? `HTTP ${res.status}`);
  }
  return data as T;
}

/** Images need X-User-Id too, so they are fetched and shown as blob URLs. */
export async function fetchImage(path: string): Promise<string> {
  let res: Response;
  try {
    res = await fetch(`${API_URL}${path}`, { headers: headers(false) });
  } catch {
    throw new NetworkError(`GET ${path} failed`);
  }
  if (!res.ok) throw new ApiError(res.status, 'no_image', `HTTP ${res.status}`);
  return URL.createObjectURL(await res.blob());
}
