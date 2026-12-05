# Codename-FigLicious

GNOME HOME is being built on Piglet, with a related visual language and room for features to be added independently.

## Current build

The initial build boots directly to a static 480×320 dashboard. It intentionally includes no navigation, controls, device integrations, or other feature behavior.

Open [`dashboard-preview/index.html`](dashboard-preview/index.html) in a desktop or mobile browser to view it.

Future functionality will be introduced one feature at a time in its own branch.

## Hardware development

The current hardware plan and its open decisions are tracked in
[`docs/hardware`](docs/hardware/README.md). Hardware changes are developed on
focused feature branches and merged into `dev` before application features are
added.

## Upstream foundation

- Piglet v3.06: <https://github.com/Hamspiced/piglet/releases/tag/v3.06>

Review Piglet's CC BY-NC-SA 4.0 terms before incorporating upstream code. This repository retains its existing MPL-2.0 license.
