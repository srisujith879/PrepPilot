import react from '@vitejs/plugin-react';
import { defineConfig } from 'vite';

// In development the C++ server runs on 8090 and Vite forwards API calls to it.
export default defineConfig({
  plugins: [react()],
  server: {
    proxy: {
      '/api': 'http://localhost:8090',
      '/ws': { target: 'ws://localhost:8090', ws: true },
    },
  },
  // Never inline fonts as data: URLs; the server's Content-Security-Policy would block them.
  build: { assetsInlineLimit: 0 },
  test: { environment: 'jsdom' },
});
