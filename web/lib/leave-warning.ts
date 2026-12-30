import { useEffect } from "react";

let question: string | null = null;

// Registered when the script loads, before any component: listeners on window run in the order
// they were added, and this one must be able to stop the others.
window.addEventListener("hashchange", (e) => {
  if (!question || window.confirm(question)) return;
  // The address has already changed. Put it back, and keep the UI from showing the other page.
  e.stopImmediatePropagation();
  window.history.pushState(null, "", e.oldURL);
  // The menu has already marked the other page
  window.dispatchEvent(new PopStateEvent("popstate"));
});

window.addEventListener("beforeunload", (e) => {
  if (question) e.preventDefault();
});

/**
 * Asks before closing the tab or going to another page of the UI, whether by a link, Back,
 * Forward or an edited address. Null: no question.
 */
export function useLeaveWarning(text: string | null) {
  useEffect(() => {
    question = text;
    return () => {
      question = null;
    };
  }, [text]);
}
