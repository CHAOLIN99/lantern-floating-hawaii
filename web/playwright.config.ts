import { defineConfig, devices } from '@playwright/test';

// Smoke test of the built site. By default it serves web/dist with `vite preview`;
// set SITE_URL to test a deployed copy instead (e.g. the GitHub Pages site).
const SITE_URL = process.env.SITE_URL;

export default defineConfig({
  testDir: 'e2e',
  timeout: 60_000,
  retries: process.env.CI ? 1 : 0,
  use: { baseURL: SITE_URL ?? 'http://localhost:4173/', trace: 'retain-on-failure' },
  projects: [{ name: 'chromium', use: { ...devices['Desktop Chrome'] } }],
  webServer: SITE_URL
    ? undefined
    : { command: 'npx vite preview --port 4173 --strictPort', url: 'http://localhost:4173/', reuseExistingServer: !process.env.CI },
});
