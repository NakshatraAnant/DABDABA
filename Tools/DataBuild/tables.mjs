// Table registry: which array of which source file becomes which generated table (docs/dev/CONTRACTS.md, section 2).
// Tables whose source file does not exist yet are skipped with a notice, so workstreams can add files independently.

export const TABLES = [
  { id: 'Prices', file: 'prices.json', path: 'items', key: 'id' },
  { id: 'Shops', file: 'shops.json', path: 'shops', key: 'id' },
  { id: 'Heists', file: 'shops.json', path: 'heists', key: 'id' },
  { id: 'Fines', file: 'fines.json', path: 'offences', key: 'id' },
  { id: 'Vehicles', file: 'vehicles.json', path: 'vehicles', key: 'id' },
  { id: 'LicenceClasses', file: 'vehicles.json', path: 'licence_classes', key: 'id' },
  { id: 'Jobs', file: 'jobs.json', path: 'jobs', key: 'id' },
  { id: 'Firearms', file: 'weapons.json', path: 'firearms', key: 'id' },
  { id: 'Melee', file: 'weapons.json', path: 'melee', key: 'id' },
  { id: 'FirLevels', file: 'wanted.json', path: 'levels', key: 'level' },
  { id: 'Crimes', file: 'wanted.json', path: 'crimes', key: 'id' },
  { id: 'Flats', file: 'properties.json', path: 'flats', key: 'id' },
  { id: 'Rooms', file: 'properties.json', path: 'rooms', key: 'id' },
  { id: 'Cosmetics', file: 'store.json', path: 'cosmetics', key: 'id' },
  { id: 'GoldPacks', file: 'store.json', path: 'gold_packs', key: 'sku' },
  { id: 'VipTiers', file: 'store.json', path: 'vip', key: 'sku' },
  { id: 'Needs', file: 'needs.json', path: 'needs', key: 'id' },
  { id: 'Injuries', file: 'injuries.json', path: 'injuries', key: 'id' },
  { id: 'CrashBands', file: 'injuries.json', path: 'crash_bands', key: 'id' },
  { id: 'InjurySettings', file: 'injuries.json', path: 'settings', key: 'id' },
  { id: 'Appearance', file: 'appearance.json', path: 'options', key: 'id' },
  // The whole file as one row named 'default'.
  { id: 'EconomyRules', file: 'economy.json', path: '', single: true },
  { id: 'Emotes', file: 'emotes.json', path: 'emotes', key: 'id' },
  { id: 'Events', file: 'events.json', path: 'events', key: 'id' },
  { id: 'DeviceTiers', file: 'device_tiers.json', path: 'tiers', key: 'id' },
  { id: 'HistoryMissions', file: 'history_missions.json', path: 'missions', key: 'id' },
  { id: 'HistoryPlaces', file: '../india_history_places.json', path: '', key: 'id' },
  { id: 'Zones', file: 'zones.json', path: 'zones', key: 'id' },
];
