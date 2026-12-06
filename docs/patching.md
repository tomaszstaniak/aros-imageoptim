# Reproducing and saving upstream changes

Sources are listed in `upstreams.json` with full pinned commits. A clean copy of
each lives in `upstream/<id>/` (never edited) and an editable copy in `work/<id>/`.
Our changes are kept as numbered patches in `patches/<id>/`, applied in the order
given by `patches/<id>/series`. An empty series means the unchanged pin.

`scripts/bootstrap.sh [id...]` fetches each pin into `upstream/` and makes `work/` from it with
the series applied. After changing `work/<id>`, `scripts/save-patches.sh <id>` writes its
commits back as the numbered patches and the series.
