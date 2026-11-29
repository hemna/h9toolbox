import { CHANNELS_FORMAT, CHANNELS_VERSION } from './channels-file.mjs';

// US GMRS frequencies in 10 Hz units. Slots 23–30 are the eight +5 MHz
// repeater pairs, using the same outputs as simplex slots 15–22.
const CHANNEL_STEP = 2500;
const REPEATER_SHIFT = 500000;
const GROUPS = [
  {first:1,  count:7, base:46256250, suffix:1,  tx:'simplex'},
  {first:8,  count:7, base:46756250, suffix:8,  tx:'off'},
  {first:15, count:8, base:46255000, suffix:15, tx:'simplex'},
  {first:23, count:8, base:46255000, suffix:15, tx:'repeater'},
];

function mhz(tenHz) { return (tenHz / 100000).toFixed(5); }

export function gmrsPreset() {
  const channels = GROUPS.flatMap(({first, count, base, suffix, tx}) =>
    Array.from({length:count}, (_, offset) => {
      const repeater = tx === 'repeater';
      const rx = base + CHANNEL_STEP * offset;
      const name = `${repeater ? 'RPT' : 'GMRS'}${String(suffix + offset).padStart(2, '0')}`;
      const off = {type:'off', value:'', polarity:'N'};
      // Slots 8–14 have a 0.5 W ERP limit. The Programmer's Low setting
      // does not establish that a particular radio meets that limit.
      return {
        n:first + offset, name, rx:mhz(rx), tx:tx === 'off' ? '' : mhz(rx + (repeater ? REPEATER_SHIFT : 0)),
        used:true, scan:true, rxTone:off, txTone:off, scramble:0, pttId:0, hopping:false,
        busyLock:false, power:0, mode:'NFM', offsetDirection:repeater ? 2 : 0,
      };
    }));
  return {format:CHANNELS_FORMAT, formatVersion:CHANNELS_VERSION, model:'TD-H9',
    mode:'GMRS', replaceAll:false, channels};
}
