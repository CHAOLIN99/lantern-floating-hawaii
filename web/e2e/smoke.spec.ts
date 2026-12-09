import { expect, test, type Page } from '@playwright/test';

// Collects console errors and failed requests so each test can assert there were none.
function watch(page: Page) {
  const problems: string[] = [];
  page.on('console', (m) => { if (m.type() === 'error') problems.push(`console: ${m.text()}`); });
  page.on('pageerror', (e) => problems.push(`pageerror: ${e.message}`));
  page.on('response', (r) => { if (r.status() >= 400) problems.push(`${r.status()} ${r.url()}`); });
  return problems;
}

async function imagesLoaded(page: Page) {
  const broken = await page.$$eval('img', (imgs) =>
    imgs.filter((i) => i.complete && i.naturalWidth === 0).map((i) => i.getAttribute('src')));
  expect(broken, 'broken images').toEqual([]);
}

test('live render starts, or falls back to the still when WebGL 2 is missing', async ({ page }) => {
  const problems = watch(page);
  await page.goto('./');
  await expect(page.locator('canvas#canvas')).toBeAttached();
  // Loading shows a role=status overlay; wait for it to finish (the .data file is large).
  await expect(page.locator('.stage-status[role="status"]')).toHaveCount(0, { timeout: 45_000 });
  await expect(page.getByRole('heading', { name: 'The renderer stopped' })).toHaveCount(0);
  const unsupported = await page.getByRole('heading', { name: 'The live render cannot run here' }).count();
  if (unsupported) await expect(page.locator('.stage-fallback img')).toBeVisible();
  // A headless browser without a GPU may log WebGL warnings as errors; only fail on our own crashes.
  expect(problems.filter((p) => !/WebGL|GL_|GPU/i.test(p))).toEqual([]);
});

for (const { path, heading } of [
  { path: './#/journey', heading: 'Journey' },
  { path: './#/references', heading: 'References' },
]) {
  test(`${heading} page renders without errors`, async ({ page }) => {
    const problems = watch(page);
    await page.goto(path);
    await expect(page.getByRole('heading', { level: 1, name: heading })).toBeVisible();
    await page.waitForLoadState('networkidle');
    await imagesLoaded(page);
    expect(problems).toEqual([]);
  });
}

test('unknown routes show the not-found page', async ({ page }) => {
  await page.goto('./#/no-such-page');
  await expect(page.getByRole('heading', { name: 'Page not found' })).toBeVisible();
});
