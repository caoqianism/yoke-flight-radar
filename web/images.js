export const images = [
  ['bootloader.bin', 0, 'cc1ed5fb9b4ab4e170c0834eb72dbbd40f21547eb7df20021adb880f0cbce1ed'],
  ['partition-table.bin', 0x8000, '5295e8c42d6fb5f95e4e8a185932c6191d27cfc5078322475347e40e71af815a'],
  ['yoke_flight_radar.bin', 0x10000, '7f34dbcd83eefe776b4a15bdfd0c36a1fde9df4baf9e58e4b5db20b6bab2b590']
];
export async function digest(bytes) {
  const hash = await crypto.subtle.digest('SHA-256', bytes);
  return Array.from(new Uint8Array(hash), x => x.toString(16).padStart(2,'0')).join('');
}
