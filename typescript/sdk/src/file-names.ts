/**
 * The file name rule of the asset module's `register_file`: the one TS copy.
 * The module refuses a name only after the bytes are uploaded, so an upload
 * client checks the name first.
 */

/** The rule in words, for an error message. */
export const PLAIN_FILE_NAME_RULE =
  "no '/', '\\', ':' or control character, no '.' or space at the end, and no Windows device name such as NUL or COM1.pak";

const WINDOWS_DEVICE = /^(CON|PRN|AUX|NUL|CONIN\$|CONOUT\$|(COM|LPT)[0-9¹²³])$/;

/**
 * True when `name` is one plain file name: a name that stays a file in its
 * folder on any client OS.
 */
export function isPlainFileName(name: string): boolean {
  if (name === '' || name.endsWith('.') || name.endsWith(' ')) return false;
  for (const ch of name) {
    const code = ch.codePointAt(0) ?? 0;
    if (ch === '/' || ch === '\\' || ch === ':' || code < 0x20 || (code >= 0x7f && code <= 0x9f)) return false;
  }
  // The part before the first '.', with ASCII letters in upper case (not a
  // Unicode upper case: 'ı' stays 'ı').
  const stem = name
    .split('.')[0]
    .replace(/ +$/, '')
    .replace(/[a-z]/g, (c) => c.toUpperCase());
  return !WINDOWS_DEVICE.test(stem);
}
