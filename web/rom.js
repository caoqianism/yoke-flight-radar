import {Transport,ESPLoader} from '@espressif/esptool-js';
export function createLoader(port) {
  const transport = new Transport(port);
  const terminal = {clean(){},write(){},writeLine(){}};
  // USB Serial/JTAG does not need a speed change. Reopening can reset the C3.
  return new ESPLoader({transport, baudrate:115200, romBaudrate:115200,terminal});
}
