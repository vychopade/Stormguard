import { defineConfig } from 'vite';
import preact from '@preact/preset-vite';

// `npm run dev` proxies /ws and /api to a running bridge on :8080.
export default defineConfig({
  plugins: [preact()],
  server: {
    port: 5173,
    proxy: {
      '/ws': { target: 'ws://localhost:8080', ws: true },
      '/api': 'http://localhost:8080',
    },
  },
  build: { target: 'es2022', sourcemap: true },
});
