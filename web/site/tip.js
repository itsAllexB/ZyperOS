/* The tip card's currency and the page's copy buttons. The checkouts stay plain
   links and the currency choice works by CSS alone; this only picks a first
   currency and makes the copy buttons work. */
(() => {
  // The first currency, from the visitor's first language: Brazil pays with
  // Pix, Europe in euros, everyone else in US dollars. A region decides when
  // the tag has one (pt-PT euros, fr-CA dollars); a bare language goes by
  // where most of its speakers are (pt Brazil, the EU's own languages euros).
  // ?currency=usd|eur|brl in the address picks one outright.
  const EUROPE = new Set(('AT BE BG HR CY CZ DK EE FI FR DE GR HU IE IT LV LT LU MT NL PL PT RO SK SI ES SE '
    + 'AD MC SM VA ME XK CH LI').split(' '));
  const EU_LANGUAGES = new Set('bg hr cs da nl et fi fr de el hu ga it lv lt mt pl ro sk sl es sv ca eu gl lb'.split(' '));
  const firstCurrency = () => {
    const asked = new URLSearchParams(location.search).get('currency');
    if (asked && /^(usd|eur|brl)$/i.test(asked)) return asked.toLowerCase();
    const tag = (navigator.languages && navigator.languages[0]) || navigator.language || '';
    const [language = '', ...rest] = tag.split('-');
    const region = rest.find(part => /^[A-Za-z]{2}$/.test(part));
    if (region) {
      const r = region.toUpperCase();
      return r === 'BR' ? 'brl' : EUROPE.has(r) ? 'eur' : 'usd';
    }
    const l = language.toLowerCase();
    return l === 'pt' ? 'brl' : EU_LANGUAGES.has(l) ? 'eur' : 'usd';
  };
  const choice = document.querySelector(`.tip-currency input[value="${firstCurrency()}"]`);
  if (choice) choice.checked = true;

  // Copy a text to the clipboard; where that fails, show it to copy by hand
  const copy = async (text, status, done) => {
    try {
      await navigator.clipboard.writeText(text);
      status.textContent = done;
    } catch {
      status.textContent = `Copy this: ${text}`;
    }
    status.hidden = false;
  };

  const pixStatus = document.querySelector('.tip-pix-status');
  for (const button of document.querySelectorAll('.tip-pix-copy')) {
    if (!pixStatus) break;
    button.hidden = false;
    button.addEventListener('click', () => copy(button.dataset.copy, pixStatus, button.dataset.copied));
  }

  // Optional sharing aid
  const share = document.querySelector('.tip-copy');
  const shareStatus = document.querySelector('.tip-copy-status');
  if (share && shareStatus) {
    share.hidden = false;
    share.addEventListener('click', async () => {
      try {
        await navigator.clipboard.writeText('https://zyperos.com/');
        shareStatus.textContent = 'Copied. The link is ready to share.';
      } catch {
        shareStatus.textContent = 'Copy this link: https://zyperos.com/';
      }
      shareStatus.hidden = false;
    });
  }
})();
