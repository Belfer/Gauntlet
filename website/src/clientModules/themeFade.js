// Fades between the light and dark themes instead of switching at once.
//
// The theme toggle's click is caught before Docusaurus sees it, then replayed inside a
// view transition, so the browser crossfades the old page into the new one (colours,
// the themed screenshot, everything). Browsers without view transitions get a short
// CSS colour transition instead. With "reduce motion" set, the theme switches at once.
import ExecutionEnvironment from '@docusaurus/ExecutionEnvironment';

const FADE_MS = 700; // Keep in sync with --ms-theme-fade in custom.css.

function themeChanged(before) {
  // Resolves once Docusaurus has applied the new theme (it sets data-theme on <html>),
  // straight away if it already has: the click usually updates it synchronously.
  return new Promise((resolve) => {
    const html = document.documentElement;
    if (html.dataset.theme !== before) {
      resolve();
      return;
    }
    const done = () => {
      observer.disconnect();
      clearTimeout(timer);
      resolve();
    };
    const observer = new MutationObserver(() => {
      if (html.dataset.theme !== before) done();
    });
    observer.observe(html, { attributes: true, attributeFilter: ['data-theme'] });
    const timer = setTimeout(done, 500); // Never hold the page if nothing changes.
  });
}

if (ExecutionEnvironment.canUseDOM) {
  let replaying = false;

  document.addEventListener(
    'click',
    (event) => {
      if (replaying) return;
      const button = event.target instanceof Element && event.target.closest('[class*="colorModeToggle"] button');
      if (!button) return;
      if (window.matchMedia('(prefers-reduced-motion: reduce)').matches) return;
      if (document.visibilityState !== 'visible') return; // Nothing to see; don't wait on frames.

      // Stop this click; replay it below, where the change can be animated.
      event.preventDefault();
      event.stopImmediatePropagation();
      const html = document.documentElement;
      const before = html.dataset.theme;
      const replay = () => {
        replaying = true;
        button.click();
        replaying = false;
        return themeChanged(before);
      };

      if (typeof document.startViewTransition === 'function') {
        document.startViewTransition(replay);
      } else {
        html.classList.add('theme-fading');
        replay().then(() => setTimeout(() => html.classList.remove('theme-fading'), FADE_MS));
      }
    },
    true, // Capture: runs before React's own click handling.
  );
}
