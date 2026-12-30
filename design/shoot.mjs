// Renders the design previews and the social image to PNG in design/out.
// Usage: bun design/shoot.mjs   (needs playwright-core and Google Chrome)
import { chromium } from "playwright-core";
import { fileURLToPath } from "node:url";

const here = fileURLToPath(new URL(".", import.meta.url));
// A narrow crop of each screen, readable on a phone.
const crops = {
  perch: [600, 20, 720, 720], talk: [580, 90, 740, 740], act: [720, 60, 720, 720],
  shape: [600, 88, 680, 680], agents: [40, 210, 690, 690],
};
const browser = await chromium.launch({ channel: "chrome" });
const page = await browser.newPage({ viewport: { width: 1440, height: 900 }, deviceScaleFactor: 2 });
await page.goto(`file://${here}out/screens.html`);
await page.evaluate(() => document.fonts.ready);
for (const [id, [x, y, width, height]] of Object.entries(crops)) {
  await page.locator(`#${id}`).screenshot({ path: `${here}out/${id}.png` });
  const box = await page.locator(`#${id}`).evaluate((el) => ({ x: el.offsetLeft, y: el.offsetTop }));
  await page.screenshot({ path: `${here}out/${id}-phone.png`, fullPage: true, clip: { x: box.x + x, y: box.y + y, width, height } });
}

// Social image: the hero during a call
await page.setViewportSize({ width: 1200, height: 630 });
await page.goto(`file://${here}../site/index.html`);
await page.addStyleTag({ content: ".hero{min-height:0!important}.nav,.hint,.proof,.hero .btn{display:none!important}.words{padding-top:80px!important}" });
await page.waitForTimeout(2500);
await page.screenshot({ path: `${here}out/og.png` });
await browser.close();
