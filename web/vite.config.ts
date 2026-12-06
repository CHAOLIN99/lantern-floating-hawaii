import { defineConfig } from 'vite';
import react from '@vitejs/plugin-react';

// base './': every asset URL is relative, so the build works under any GitHub Pages repository
// subpath. Routes live in the URL hash (HashRouter), so the static host never sees them.
export default defineConfig({
  base: './',
  plugins: [react()],
});
