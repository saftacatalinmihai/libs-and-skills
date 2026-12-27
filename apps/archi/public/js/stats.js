// Counts visits with Plausible, on the public site only. A copy of the editor on another
// address asks nothing of plausible.io.
//
// Every model is reported as one page, /m/, because the dashboard is public and a list of
// the models that exist is not. The part of a link after # holds the key; it is not sent.
const SITE = "archi.mihai-safta.dev", DASHBOARD = "mihai-safta.dev";

if (location.hostname === SITE) {
  const script = document.createElement("script");
  script.dataset.domain = DASHBOARD;
  script.src = "https://plausible.io/js/script.manual.js";
  document.head.append(script);
  // Until that script has arrived, calls wait in a queue, as in Plausible's own snippet.
  window.plausible = window.plausible || function () { (window.plausible.q = window.plausible.q || []).push(arguments); };
  window.plausible("pageview", { u: location.origin + (location.pathname.startsWith("/m/") ? "/m/" : location.pathname) + location.search });
}
