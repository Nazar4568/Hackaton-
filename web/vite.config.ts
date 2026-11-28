import { defineConfig } from 'vite';
import react from '@vitejs/plugin-react';

export default defineConfig({
  plugins: [react()],
  // shared/rooms.json lives outside web/ and is imported into the bundle.
  server: { port: 5173, fs: { allow: ['..'] } },
});
