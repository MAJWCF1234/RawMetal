# Ashfall / The Silent Acre

Source for the Ashfall that ships in the exe (assets.rc 7228,
`src/assets/campaigns/ashfall-silent-acre.rmc`, listed as
`Ashfall - The Silent Acre.rmc` so saves made with the loose release copy load).

Run from this folder, Python 3.9 or newer:

    python -B acre.py      # writes acre.rmc and stations.json
    python -B audit.py     # export checks: catalogue slots, water joins, shore clearance
    python -B sheet.py     # writes Field map.svg

The output lands here, never in the game. To ship a change, copy `acre.rmc` over
`src/assets/campaigns/ashfall-silent-acre.rmc` and rebuild.
`cat.json` is the model catalogue as it stood when the map was made (slot and size
per model). If a slot moves, refresh it from `src/assets/library/catalog.json`.

The field map players get in the docs is `docs/Content/Ashfall/silent-acre-field-map.png`.

The old Exclusion Zone (`tools/ashfall/build_zone.py`) is not listed in the game any
more. It is the bench a dozen AI, streaming and storm tests stand on, and it stays
built into the exe for them.
