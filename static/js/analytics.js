// Cookie-free usage counting with PostHog. This file is only loaded when POSTHOG_KEY is set on the server.
// It stores nothing in the browser (persistence "memory"), takes no automatic clicks and no session recordings,
// and it respects the browser's "Do Not Track" setting.
(() => {
  "use strict";
  const me = document.currentScript;
  const key = me && me.dataset.key;
  const host = me && me.dataset.host;
  if (!key || !host || navigator.doNotTrack === "1") return;

  const script = document.createElement("script");
  script.async = true;
  script.src = host.replace(".i.posthog.com", "-assets.i.posthog.com") + "/static/array.js";
  script.onload = () => {
    if (!window.posthog || !window.posthog.init) return;
    window.posthog.init(key, {
      api_host: host,
      persistence: "memory",
      autocapture: false,
      disable_session_recording: true,
      capture_pageview: true,
      person_profiles: "identified_only",
    });
  };
  document.head.appendChild(script);
})();
