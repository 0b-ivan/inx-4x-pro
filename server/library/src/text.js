// Getrennt vom Einstiegsmodul: Workers erlauben dort keine weiteren Exporte.

// Muss unter dem Eintragslimit des OPDS-Parsers der Firmware bleiben (62).
export const PAGE_SIZE = 30;

// Kleinschreibung ohne Akzente, damit "Uber" auf der E-Ink-Tastatur "Über" findet.
export function fold(text) {
  return text.toLowerCase().replace(/ß/g, "ss").normalize("NFKD").replace(/\p{M}/gu, "");
}

// "Autor - Titel.epub"; ohne " - " ist der ganze Name der Titel.
export function describe(key) {
  const name = key.slice(key.lastIndexOf("/") + 1, -".epub".length).normalize("NFC");
  const split = name.indexOf(" - ");
  if (split < 0) return { author: "", title: name };
  return { author: name.slice(0, split).trim(), title: name.slice(split + 3).trim() };
}
