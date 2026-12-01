// Shared screen samples for all catalog versions. Catalog-specific screenshots take precedence.
const shared = new URL('./catalog/shots/', import.meta.url);
const samples = {
  brick_breaker: [['brick_breaker.png', 'Opening board recreated from the game’s drawing code']],
  maze_chase: [
    ['maze-chase-1.png', 'Collecting dots while the prowlers give chase'],
    ['maze-chase-2.png', 'Later in the maze with fewer dots left'],
  ],
  snake: [['snake.png', 'Snake after collecting an apple']],
  reversi: [['reversi.png', 'Othello after the opening move and the radio’s reply']],
  mines: [['mines.png', 'A revealed area with numbered squares and flagged mines']],
  pool: [['pool.png', 'Aiming the cue ball at the rack']],
  fuse_maze: [['fuse_maze.png', 'A charge clears foam as the player searches for cores']],
  blast_grid: [['blast_grid.png', 'Two pulse anchors placed before firing']],
  relay_tanks: [['relay_tanks.png', 'The first relay is lit, with a shot in flight']],
  shaft_runner: [['shaft_runner.png', 'One kit collected as the steam vents open']],
  stack_shift: [['stack_shift.png', 'The playfield, next piece and charge counter']],
  sea_fight: [['sea_fight.png', 'A radio match in Room 16 after a hit']],
  radio_pool: [['radio_pool.png', 'Lining up a shot in Radio Room 16 after the break']],
  aprs: [
    ['aprs-list.png', 'Stations heard on APRS'],
    ['aprs-map.png', 'Station positions around a GPS fix'],
    ['aprs-messages.png', 'The APRS message inbox'],
  ],
  sat_pass: [
    ['sat-list.png', 'The next satellite passes for a sample location'],
    ['sat-plot.png', 'Satellite paths across the sky'],
    ['sat-track.png', 'Pass tracking with a Doppler-adjusted frequency'],
  ],
  gps: [
    ['gps-position.png', 'Coordinates, altitude and time from a sample fix'],
    ['gps-signals.png', 'Satellite signal strengths'],
    ['gps-sky.png', 'Satellite positions in the sky'],
  ],
  tracker: [
    ['tracker-map.png', 'A recorded GPS trail in the Map view'],
    ['tracker-radar.png', 'Distance and bearing to a destination in Radar'],
  ],
  bootscreen: [['bootscreen.png', 'Previewing an example boot logo on the radio']],
  waypoints: [['waypoints.png', 'Browsing named points in Tracker Saver']],
  picture_viewer: [['picture_viewer.png', 'Viewing a sample image in DKXCEPIC']],
  passlock: [['passlock.png', 'Session lock screen with the PIN entry masked']],
  about: [['about.png', 'The firmware version and build options screen']],
  robot_36: [['robot_36.png', 'A sample image decoded on the radio']],
  aprs_monitor: [['aprs_monitor.png', 'Recent APRS packets and a sample GPS message']],
  vfo_probe: [['vfo_probe.png', 'VFO frequency fields and a sample GPS fix']],
  lock_status: [['lock_status.png', 'Diaglock showing the stock keypad locked']],
  lock_research: [['lock_research.png', 'Live keypad scan code and the raw stock lock flag']],
};

export function appPreviews(item, catalogBase) {
  if (item.screenshots?.length) {
    return item.screenshots.map(({ file, caption }) => ({ src: new URL(file, catalogBase), caption }));
  }
  if (!Object.hasOwn(samples, item.id)) return [];
  return samples[item.id].map(([file, caption]) => ({ src: new URL(file, shared), caption }));
}
