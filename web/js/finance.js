
import { apiRequest, clearSession } from "./api.js";

// --------------------------------------------------
// CONFIGURATION
// --------------------------------------------------

const SELECTED_BUSINESS_KEY = "marketmind_business_id";

const CURRENCY_DIGITS = {
    THB: 2,
    USD: 2,
    EUR: 2,
    GBP: 2,
    NPR: 2,
    JPY: 0,
    KWD: 3
};

// --------------------------------------------------
// STATE
// --------------------------------------------------

let businesses = [];
let currentBusiness = null;
let products = [];
let events = [];
let stockMovements = [];

// --------------------------------------------------
// DOM HELPERS
// --------------------------------------------------

const $ = (id) => document.getElementById(id);

function createElement(tag, className, text) {
    const element = document.createElement(tag);

    if (className) {
        element.className = className;
    }

    if (text !== undefined && text !== null) {
        element.textContent = String(text);
    }

    return element;
}

function clearElement(element) {
    element.replaceChildren();
}

function showMessage(message, type = "") {
    const element = $("financeMessage");

    element.textContent = message;
    element.className = `message ${type}`;
}

function showResult(elementId, message, isError = false) {
    const element = $(elementId);

    clearElement(element);

    const paragraph = createElement(
        "p",
        isError ? "finance-error" : "finance-result-text",
        message
    );

    element.appendChild(paragraph);
}

function handleAuthenticationError(response) {
    if (response.status === 401) {
        clearSession();
        window.location.href = "/login.html";
        return true;
    }

    return false;
}

function displayError(response, fallback) {
    return response?.data?.error ||
        response?.data?.message ||
        fallback;
}

// --------------------------------------------------
// CURRENCY
// --------------------------------------------------

function getCurrencyDigits() {
    if (currentBusiness?.minor_unit_digits !== undefined) {
        return currentBusiness.minor_unit_digits;
    }

    return CURRENCY_DIGITS[currentBusiness?.currency_code] ?? 2;
}

function getCurrencyCode() {
    return currentBusiness?.currency_code || "THB";
}

function convertToMinorUnits(value, allowNegative = false) {
    const digits = getCurrencyDigits();
    const input = String(value).trim();

    const pattern = allowNegative
        ? /^-?\d+(?:\.\d+)?$/
        : /^\d+(?:\.\d+)?$/;

    if (!pattern.test(input)) {
        throw new Error("Enter a valid monetary amount.");
    }

    const negative = input.startsWith("-");
    const unsignedInput = negative ? input.slice(1) : input;

    const parts = unsignedInput.split(".");

    if (digits === 0 && parts.length > 1) {
        throw new Error("This currency does not support decimal amounts.");
    }

    if (parts.length > 1 && parts[1].length > digits) {
        throw new Error(
            `Enter at most ${digits} decimal places for ${getCurrencyCode()}.`
        );
    }

    const multiplier = 10n ** BigInt(digits);
    const whole = BigInt(parts[0]);

    const fraction = digits === 0
        ? 0n
        : BigInt((parts[1] || "").padEnd(digits, "0"));

    let result = whole * multiplier + fraction;

    if (negative) {
        result = -result;
    }

    if (
        result > BigInt(Number.MAX_SAFE_INTEGER) ||
        result < BigInt(Number.MIN_SAFE_INTEGER)
    ) {
        throw new Error("Amount is too large.");
    }

    return Number(result);
}

function formatMoney(minorUnits) {
    const digits = getCurrencyDigits();
    const amount = Number(minorUnits) / Math.pow(10, digits);

    return new Intl.NumberFormat(undefined, {
        style: "currency",
        currency: getCurrencyCode(),
        minimumFractionDigits: digits,
        maximumFractionDigits: digits
    }).format(amount);
}

function formatDate(value) {
    if (!value) return "Unknown date";

    const normalized = String(value).replace(" ", "T");
    const date = new Date(normalized);

    if (Number.isNaN(date.getTime())) {
        return String(value);
    }

    return date.toLocaleString();
}

// --------------------------------------------------
// API HELPER
// --------------------------------------------------

function businessEndpoint(path) {
    if (!currentBusiness) {
        throw new Error("Select a business first.");
    }

    return `/api/businesses/${currentBusiness.id}${path}`;
}

async function request(path, options = {}) {
    const response = await apiRequest(
        businessEndpoint(path),
        options
    );

    if (handleAuthenticationError(response)) {
        throw new Error("Your session has expired.");
    }

    if (!response.ok) {
        throw new Error(
            displayError(response, "The request could not be completed.")
        );
    }

    return response.data;
}

// --------------------------------------------------
// BUSINESS LOADING
// --------------------------------------------------

async function loadBusinesses() {
    const response = await apiRequest("/api/businesses");

    if (handleAuthenticationError(response)) {
        return false;
    }

    if (!response.ok) {
        throw new Error(displayError(response, "Unable to load businesses."));
    }

    businesses = response.data.businesses || [];

    const select = $("businessSelect");
    clearElement(select);

    if (businesses.length === 0) {
        select.appendChild(
            createElement("option", "", "No businesses available")
        );

        currentBusiness = null;
        return false;
    }

    const savedId = sessionStorage.getItem(SELECTED_BUSINESS_KEY);

    currentBusiness =
        businesses.find(b => String(b.id) === savedId) ||
        businesses[0];

    for (const business of businesses) {
        const option = createElement(
            "option",
            "",
            business.name
        );

        option.value = business.id;
        option.selected = business.id === currentBusiness.id;

        select.appendChild(option);
    }

    sessionStorage.setItem(
        SELECTED_BUSINESS_KEY,
        String(currentBusiness.id)
    );

    updateBusinessInformation();

    return true;
}

function updateBusinessInformation() {
    if (!currentBusiness) {
        $("businessInformation").textContent = "";
        return;
    }

    $("businessInformation").textContent =
        `${getCurrencyCode()} · ${getCurrencyDigits()} decimal places`;
}

// --------------------------------------------------
// LOAD BUSINESS DATA
// --------------------------------------------------

async function loadProducts() {
    const data = await request("/products");

    products = data.products || [];

    renderProductSelectors();
}

async function loadSummary() {
    const data = await request("/finance/summary");
    const summary = data.summary;

    $("currentCapital").textContent =
        formatMoney(summary.current_capital_minor_units);

    $("inventoryValue").textContent =
        formatMoney(summary.inventory_value_minor_units);

    $("potentialProfit").textContent =
        formatMoney(summary.potential_gross_profit_minor_units);

    $("totalAssets").textContent =
        formatMoney(summary.total_assets_minor_units);

    $("totalProducts").textContent =
        Number(summary.total_products).toLocaleString();

    $("totalStock").textContent =
        Number(summary.total_stock_units).toLocaleString();
}

async function loadEvents() {
    const data = await request("/events");

    events = data.events || [];

    renderEvents();
}

async function loadStockMovements() {
    const data = await request("/stock-movements");

    stockMovements = data.movements || [];

    renderStockMovements();
}

async function refreshAll() {
    if (!currentBusiness) return;

    showMessage("Refreshing financial information...");

    try {
        await Promise.all([
            loadProducts(),
            loadSummary(),
            loadEvents(),
            loadStockMovements()
        ]);

        showMessage("Financial information updated.", "success");
    } catch (error) {
        showMessage(error.message, "error");
    }
}

// --------------------------------------------------
// PRODUCT SELECTORS
// --------------------------------------------------

function renderProductSelectors() {
    const calculationSelect = $("calculationProduct");
    const disruptionSelect = $("disruptionProduct");

    clearElement(calculationSelect);
    clearElement(disruptionSelect);

    calculationSelect.appendChild(
        createElement("option", "", "Select a product")
    );

    const allProducts = createElement(
        "option",
        "",
        "All products"
    );

    allProducts.value = "0";
    disruptionSelect.appendChild(allProducts);

    for (const product of products) {
        const calculationOption = createElement(
            "option",
            "",
            product.name
        );

        calculationOption.value = product.id;
        calculationSelect.appendChild(calculationOption);

        const disruptionOption = createElement(
            "option",
            "",
            product.name
        );

        disruptionOption.value = product.id;
        disruptionSelect.appendChild(disruptionOption);
    }
}

// --------------------------------------------------
// PRODUCT PROFIT CALCULATOR
// --------------------------------------------------

function handleProductCalculation(event) {
    event.preventDefault();

    const productId = Number($("calculationProduct").value);
    const units = Number($("calculationUnits").value);

    const product = products.find(p => Number(p.id) === productId);

    if (!product) {
        showResult("productCalculationResult", "Select a valid product.", true);
        return;
    }

    if (!Number.isSafeInteger(units) || units < 0) {
        showResult(
            "productCalculationResult",
            "Enter a valid non-negative whole number of units.",
            true
        );
        return;
    }

    calculateProductProfit(product, units);
}

async function calculateProductProfit(product, units) {
    const button = $("productCalculationForm").querySelector("button");
    button.disabled = true;

    try {
        const data = await request("/finance/product-calculation", {
            method: "POST",
            body: JSON.stringify({
                cost_price_minor_units: product.cost_price_minor_units,
                selling_price_minor_units: product.selling_price_minor_units,
                units
            })
        });

        const result = data;

        const container = $("productCalculationResult");
        clearElement(container);

        const rows = [
            ["Product", product.name],
            ["Units", units],
            ["Revenue", formatMoney(result.revenue_minor_units)],
            ["Total cost", formatMoney(result.cost_minor_units)],
            ["Gross profit", formatMoney(result.gross_profit_minor_units)],
            ["Profit margin", `${Number(result.profit_margin_percent).toFixed(2)}%`]
        ];

        for (const [label, value] of rows) {
            const row = createElement("div", "finance-result-row");
            row.append(
                createElement("span", "", label),
                createElement("strong", "", value)
            );

            container.appendChild(row);
        }
    } catch (error) {
        showResult("productCalculationResult", error.message, true);
    } finally {
        button.disabled = false;
    }
}

// --------------------------------------------------
// PROFIT MARGIN CALCULATOR
// --------------------------------------------------

async function handleMarginCalculation(event) {
    event.preventDefault();

    const button = $("marginCalculationForm").querySelector("button");
    button.disabled = true;

    try {
        const revenue = convertToMinorUnits($("marginRevenue").value);
        const profit = convertToMinorUnits($("marginProfit").value, true);

        const data = await request("/finance/margin-calculation", {
            method: "POST",
            body: JSON.stringify({
                revenue_minor_units: revenue,
                profit_minor_units: profit
            })
        });

        showResult(
            "marginCalculationResult",
            `Profit margin: ${Number(data.profit_margin_percent).toFixed(2)}%`
        );
    } catch (error) {
        showResult("marginCalculationResult", error.message, true);
    } finally {
        button.disabled = false;
    }
}

// --------------------------------------------------
// BREAK-EVEN CALCULATOR
// --------------------------------------------------

async function handleBreakEvenCalculation(event) {
    event.preventDefault();

    const button = $("breakEvenForm").querySelector("button");
    button.disabled = true;

    try {
        const selling = convertToMinorUnits($("breakEvenSelling").value);
        const cost = convertToMinorUnits($("breakEvenCost").value);
        const fixed = convertToMinorUnits($("breakEvenFixed").value);

        const data = await request("/finance/break-even", {
            method: "POST",
            body: JSON.stringify({
                selling_price_minor_units: selling,
                cost_price_minor_units: cost,
                fixed_costs_minor_units: fixed
            })
        });

        showResult(
            "breakEvenResult",
            `You must sell ${Number(data.units_required).toLocaleString()} units to break even.`
        );
    } catch (error) {
        showResult("breakEvenResult", error.message, true);
    } finally {
        button.disabled = false;
    }
}

// --------------------------------------------------
// INFLATION SIMULATION
// --------------------------------------------------

async function handleInflation(event) {
    event.preventDefault();

    const rate = Number($("inflationRate").value);
    const passToPrice = $("passInflationToPrice").checked;

    if (!Number.isFinite(rate) || rate <= 0 || rate > 10000) {
        showResult("inflationResult", "Enter an inflation rate greater than 0 and no more than 10,000%.", true);
        return;
    }

    const confirmed = window.confirm(
        `Apply ${rate}% inflation to all product costs?` +
        (passToPrice
            ? "\nSelling prices will also increase."
            : "\nSelling prices will remain unchanged.")
    );

    if (!confirmed) return;

    const button = $("inflationForm").querySelector("button");
    button.disabled = true;

    try {
        const data = await request("/events/inflation", {
            method: "POST",
            body: JSON.stringify({
                rate_percent: rate,
                pass_to_price: passToPrice ? 1 : 0
            })
        });

        showResult(
            "inflationResult",
            `Inflation applied successfully. ${data.changed_count} product(s) affected.`
        );

        await refreshAll();
    } catch (error) {
        showResult("inflationResult", error.message, true);
    } finally {
        button.disabled = false;
    }
}

// --------------------------------------------------
// SUPPLY DISRUPTION
// --------------------------------------------------

async function handleSupplyDisruption(event) {
    event.preventDefault();

    const productId = Number($("disruptionProduct").value);
    const percentage = Number($("disruptionPercentage").value);

    if (
        !Number.isFinite(percentage) ||
        percentage <= 0 ||
        percentage > 100
    ) {
        showResult(
            "disruptionResult",
            "Enter a percentage greater than 0 and no more than 100.",
            true
        );
        return;
    }

    const target = productId === 0
        ? "all products"
        : products.find(p => Number(p.id) === productId)?.name;

    if (!target) {
        showResult("disruptionResult", "Select a valid product.", true);
        return;
    }

    const confirmed = window.confirm(
        `Apply a ${percentage}% supply disruption to ${target}?\n\nThis will permanently reduce current stock.`
    );

    if (!confirmed) return;

    const button = $("disruptionForm").querySelector("button");
    button.disabled = true;

    try {
        const data = await request("/events/supply-disruption", {
            method: "POST",
            body: JSON.stringify({
                product_id: productId,
                percent_lost: percentage
            })
        });

        showResult(
            "disruptionResult",
            `Supply disruption applied. ${data.units_lost} unit(s) lost.`
        );

        await refreshAll();
    } catch (error) {
        showResult("disruptionResult", error.message, true);
    } finally {
        button.disabled = false;
    }
}

// --------------------------------------------------
// EVENT HISTORY
// --------------------------------------------------

function renderEvents() {
    const container = $("eventHistory");
    clearElement(container);

    if (events.length === 0) {
        container.appendChild(
            createElement("p", "muted", "No economic events recorded yet.")
        );
        return;
    }

    for (const event of events) {
        const card = createElement("article", "finance-history-item");

        const information = createElement("div", "finance-history-information");

        information.append(
            createElement("strong", "", event.description || event.event_type),
            createElement(
                "span",
                "muted",
                `${event.products_affected} product(s) affected · ${formatDate(event.created_at)}`
            )
        );

        if (event.rate_percent !== undefined && event.rate_percent !== null) {
            information.appendChild(
                createElement("span", "muted", `Rate: ${event.rate_percent}%`)
            );
        }

        if (event.units_lost !== undefined && event.units_lost !== null) {
            information.appendChild(
                createElement("span", "muted", `Units lost: ${event.units_lost}`)
            );
        }

        const button = createElement("button", "secondary-button", "View details");
        button.type = "button";
        button.addEventListener("click", () => loadEventItems(event));

        card.append(information, button);
        container.appendChild(card);
    }
}

async function loadEventItems(event) {
    const container = $("eventItems");
    const heading = $("eventDetailsHeading");

    heading.textContent = `Event #${event.id}: ${event.description || event.event_type}`;
    clearElement(container);
    container.appendChild(createElement("p", "muted", "Loading event details..."));

    try {
        const data = await request(`/events/${event.id}/items`);

        clearElement(container);

        const items = data.items || [];

        if (items.length === 0) {
            container.appendChild(
                createElement("p", "muted", "No product details recorded for this event.")
            );
            return;
        }

        for (const item of items) {
            const card = createElement("article", "finance-history-item");

            const information = createElement("div", "finance-history-information");

            information.appendChild(
                createElement("strong", "", item.product_name)
            );

            information.appendChild(
                createElement(
                    "span",
                    "muted",
                    `Stock: ${item.old_stock} → ${item.new_stock}`
                )
            );

            information.appendChild(
                createElement(
                    "span",
                    "muted",
                    `Cost: ${formatMoney(item.old_cost_minor_units)} → ${formatMoney(item.new_cost_minor_units)}`
                )
            );

            information.appendChild(
                createElement(
                    "span",
                    "muted",
                    `Selling price: ${formatMoney(item.old_selling_minor_units)} → ${formatMoney(item.new_selling_minor_units)}`
                )
            );

            card.appendChild(information);
            container.appendChild(card);
        }
    } catch (error) {
        clearElement(container);
        container.appendChild(
            createElement("p", "finance-error", error.message)
        );
    }
}

// --------------------------------------------------
// STOCK MOVEMENT HISTORY
// --------------------------------------------------

function renderStockMovements() {
    const container = $("stockMovementHistory");
    clearElement(container);

    if (stockMovements.length === 0) {
        container.appendChild(
            createElement("p", "muted", "No stock movements recorded yet.")
        );
        return;
    }

    for (const movement of stockMovements) {
        const card = createElement("article", "finance-history-item");

        const information = createElement("div", "finance-history-information");

        const direction = movement.direction === "IN" ? "Stock In" : "Stock Out";

        information.append(
            createElement("strong", "", movement.product_name),
            createElement(
                "span",
                "muted",
                `${direction} · ${movement.movement_type}`
            ),
            createElement(
                "span",
                "muted",
                `Quantity: ${movement.quantity} · Stock: ${movement.old_stock} → ${movement.new_stock}`
            ),
            createElement(
                "span",
                "muted",
                `Value: ${formatMoney(movement.value_minor_units)}`
            ),
            createElement(
                "span",
                "muted",
                `${movement.reason || ""} ${movement.note || ""}`
            ),
            createElement("span", "muted", formatDate(movement.created_at))
        );

        card.appendChild(information);
        container.appendChild(card);
    }
}

// --------------------------------------------------
// BUSINESS SWITCHING
// --------------------------------------------------

$("businessSelect").addEventListener("change", async (event) => {
    const selectedId = Number(event.target.value);

    const selected = businesses.find(
        business => Number(business.id) === selectedId
    );

    if (!selected) return;

    currentBusiness = selected;

    sessionStorage.setItem(
        SELECTED_BUSINESS_KEY,
        String(currentBusiness.id)
    );

    updateBusinessInformation();

    await refreshAll();
});

// --------------------------------------------------
// EVENT LISTENERS
// --------------------------------------------------

$("refreshButton").addEventListener("click", refreshAll);

$("productCalculationForm").addEventListener(
    "submit",
    handleProductCalculation
);

$("marginCalculationForm").addEventListener(
    "submit",
    handleMarginCalculation
);

$("breakEvenForm").addEventListener(
    "submit",
    handleBreakEvenCalculation
);

$("inflationForm").addEventListener(
    "submit",
    handleInflation
);

$("disruptionForm").addEventListener(
    "submit",
    handleSupplyDisruption
);

// --------------------------------------------------
// INITIALIZATION
// --------------------------------------------------

async function initializeFinance() {
    if (!sessionStorage.getItem("marketmind_token")) {
        window.location.href = "/login.html";
        return;
    }

    try {
        const success = await loadBusinesses();

        if (!success || !currentBusiness) {
            showMessage("Create a business before using the Finance Centre.", "error");
            return;
        }

        await refreshAll();
    } catch (error) {
        showMessage(error.message, "error");
    }
}

initializeFinance();
