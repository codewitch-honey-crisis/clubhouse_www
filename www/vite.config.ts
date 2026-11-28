import { defineConfig } from 'vite'
import react from '@vitejs/plugin-react'

// During `npm run dev`, the WebSocket is proxied to the real device so the UI
// can be developed on the PC against live data. Override the address with
// e.g.  DEVICE=192.168.1.50 npm run dev
const device = process.env.DEVICE ?? 'esp01.local'

export default defineConfig({
  plugins: [react()],
  base: '/',
  build: {
    outDir: 'dist',
    emptyOutDir: true,
    sourcemap: false,
    // keep the number of files (and therefore flash handlers) small
    assetsInlineLimit: 4096,
    modulePreload: { polyfill: false },
    cssCodeSplit: false,
  },
  server: {
    proxy: {
      '/ws': { target: `ws://${device}`, ws: true, changeOrigin: true },
    },
  },
})
