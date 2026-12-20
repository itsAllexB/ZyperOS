// ZyperOS's facts, as the bot's answers say them (answers.js). tools/facts.py
// writes this file from where each one lives in the repository (python3
// tools/facts.py --write), and make check-facts fails when it is stale: edit
// the sources, never here.
export const FACTS = {
  "installer": [
    "GKD Pixel 2",
    "TrimUI Brick",
    "TrimUI Smart Pro",
    "R36S",
    "TrimUI Brick Pro",
    "BatleXP G350",
    "TrimUI Smart Pro S",
    "Powkiddy RGB20S",
    "Anbernic RG35XX SP"
  ],
  "closed": [
    "TrimUI Brick",
    "TrimUI Smart Pro",
    "TrimUI Brick Pro",
    "TrimUI Smart Pro S"
  ],
  "wifi_built_in": [
    "TrimUI Brick",
    "TrimUI Smart Pro",
    "Anbernic RG35XX SP",
    "TrimUI Smart Pro S",
    "R36S Plus",
    "TrimUI Brick Pro"
  ],
  "wifi_adapter": [
    "GKD Pixel 2",
    "R36S",
    "BatleXP G350",
    "R36H",
    "Powkiddy RGB20S",
    "R46H"
  ],
  "update_battery": 25
};
