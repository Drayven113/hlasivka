// Two-language UI. Every user-facing string is written inline as t('česky', 'English'), so both stay side by side.
// The language comes from the engine (settings.lang: "cs" | "en"); changing it reloads the page.
let lang = 'en';
try { lang = localStorage.getItem('hlas.lang') || (navigator.language || 'en').slice(0, 2); } catch {}
lang = lang === 'cs' || lang === 'sk' ? 'cs' : 'en';
document.documentElement.lang = lang;

export const t = (cs, en) => (lang === 'cs' ? cs : en);
export const getLang = () => lang;
export function setLang(l, reload = true) {
  const next = l === 'cs' ? 'cs' : 'en';
  try { localStorage.setItem('hlas.lang', next); } catch {}
  if (next !== lang && reload) location.reload();
  lang = next;
  document.documentElement.lang = lang;
}
