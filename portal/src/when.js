// When something happened, as the Board shows it: the day and the time in
// UTC, with the year when it is not this one ("5 Jan, 09:07 UTC"), as the
// page's language writes a date
import { html } from "./http.js";
import { lang, locale } from "./i18n.js";

export function when(t, code = lang()) {
  const d = new Date(t), year = d.getUTCFullYear() !== new Date().getUTCFullYear();
  return d.toLocaleString(locale(code), { day: "numeric", month: "short", ...(year ? { year: "numeric" } : {}), hour: "2-digit", minute: "2-digit", timeZone: "UTC" }) + " UTC";
}
// The same, in a <time> tag a browser and a screen reader can read
export const timeTag = t => html`<time datetime="${new Date(t).toISOString()}">${when(t)}</time>`;
