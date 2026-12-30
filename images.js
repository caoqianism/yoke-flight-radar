export const images = [
  ['bootloader.bin', 0, 'cc1ed5fb9b4ab4e170c0834eb72dbbd40f21547eb7df20021adb880f0cbce1ed'],
  ['partition-table.bin', 0x8000, '5295e8c42d6fb5f95e4e8a185932c6191d27cfc5078322475347e40e71af815a'],
  ['yoke_flight_radar.bin', 0x10000, 'c38487e42e4a897932044b439d91251d020829cb56a02b77d0f00166b83a3d9f']
];
export async function digest(bytes) {
  const hash = await crypto.subtle.digest('SHA-256', bytes);
  return Array.from(new Uint8Array(hash), x => x.toString(16).padStart(2,'0')).join('');
}
