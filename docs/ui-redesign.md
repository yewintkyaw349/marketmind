# MarketMind UI redesign

## What changed

- Replaced the old account-card dashboard with a business overview workspace.
- Added a shared purple navigation rail to the authenticated pages: Overview, Businesses, Inventory, Finance and Simulation.
- Applied a consistent light analytics theme with white panels, soft lavender surfaces, rounded cards and responsive layouts.
- Added responsive dashboard KPI cards, stock-by-product bars, stock-health distribution, low-stock attention list and quick links.

## Live dashboard data

The dashboard uses the existing authenticated C API:

- `GET /api/auth/me` for the signed-in user's name.
- `GET /api/businesses` for the business selector and currency formatting.
- `GET /api/businesses/{id}/finance/summary` for current capital, inventory value, potential gross profit, product count and total stock.
- `GET /api/businesses/{id}/products` for product-level stock visualizations.

No sample revenue, order history or historical trend data is fabricated. The stock-health visualization uses the same 10-unit low-stock threshold as `web/js/inventory.js`.

## Files changed

- `web/dashboard.html`
- `web/css/style.css`
- `web/js/dashboard.js`
- `web/js/auth.js`
- `web/js/app-shell.js` (new)

The C backend, database schema, API routes, authentication flow and existing module logic were left intact.
