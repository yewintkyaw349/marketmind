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
// DOM ELEMENTS
// --------------------------------------------------

const businessSelect = document.getElementById("businessSelect");
const businessInformation = document.getElementById("businessInformation");

const productOverview = document.getElementById("productOverview");

const inflationForm = document.getElementById("inflationForm");
const inflationRate = document.getElementById("inflationRate");
const passToPrice = document.getElementById("passToPrice");
const applyInflationButton = document.getElementById("applyInflationButton");

const supplyForm = document.getElementById("supplyForm");
const supplyProduct = document.getElementById("supplyProduct");
const supplyRate = document.getElementById("supplyRate");
const applySupplyButton = document.getElementById("applySupplyButton");

const simulationMessage = document.getElementById("simulationMessage");

const eventList = document.getElementById("eventList");
const eventDetails = document.getElementById("eventDetails");

const refreshButton = document.getElementById("refreshButton");
const refreshEventsButton = document.getElementById("refreshEventsButton");

// --------------------------------------------------
// APPLICATION STATE
// --------------------------------------------------

let businesses = [];
let currentBusiness = null;
let products = [];
let events = [];

let selectedEventId = null;

// --------------------------------------------------
// AUTHENTICATION
// --------------------------------------------------

function handleAuthenticationError(response) {
    if (response.status === 401) {
        clearSession();
        window.location.href = "/login.html";
        return true;
    }

    return false;
}

// --------------------------------------------------
// GENERAL HELPERS
// --------------------------------------------------

function createElement(tag, className = "", text = "") {
    const element = document.createElement(tag);

    if (className) {
        element.className = className;
    }

    if (text !== undefined && text !== null) {
        element.textContent = String(text);
    }

    return element;
}

function showMessage(message, type = "") {
    simulationMessage.textContent = message;
    simulationMessage.className = `message ${type}`;
}

function setButtonLoading(button, loading, normalText, loadingText) {
    button.disabled = loading;
    button.textContent = loading ? loadingText : normalText;
}

function validatePercentage(value, label) {
    const number = Number(value);

    if (
        value.trim() === "" ||
        !Number.isFinite(number) ||
        number <= 0 ||
        number > 100
    ) {
        throw new Error(
            `${label} must be greater than 0 and no more than 100.`
        );
    }

    return number;
}

// --------------------------------------------------
// CURRENCY HELPERS
// --------------------------------------------------

function getCurrencyDigits() {
    if (currentBusiness?.minor_unit_digits !== undefined) {
        return currentBusiness.minor_unit_digits;
    }

    const code = currentBusiness?.currency_code;

    if (code && CURRENCY_DIGITS[code] !== undefined) {
        return CURRENCY_DIGITS[code];
    }

    return 2;
}

function formatMoney(minorUnits) {
    const digits = getCurrencyDigits();

    const amount = Number(minorUnits) / Math.pow(10, digits);

    const currencyCode = currentBusiness?.currency_code || "USD";

    return new Intl.NumberFormat(undefined, {
        style: "currency",
        currency: currencyCode,
        minimumFractionDigits: digits,
        maximumFractionDigits: digits
    }).format(amount);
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
        throw new Error(
            response.data?.error || "Could not load businesses."
        );
    }

    businesses = response.data.businesses || [];

    businessSelect.replaceChildren();

    if (businesses.length === 0) {
        currentBusiness = null;

        businessInformation.textContent =
            "Create a business before using economic simulations.";

        window.location.href = "/businesses.html";

        return false;
    }

    const savedId = sessionStorage.getItem(SELECTED_BUSINESS_KEY);

    currentBusiness = businesses.find(
        business => String(business.id) === savedId
    );

    if (!currentBusiness) {
        currentBusiness = businesses[0];
    }

    sessionStorage.setItem(
        SELECTED_BUSINESS_KEY,
        String(currentBusiness.id)
    );

    businesses.forEach(business => {
        const option = createElement(
            "option",
            "",
            `${business.name} (${business.currency_code})`
        );

        option.value = String(business.id);

        businessSelect.appendChild(option);
    });

    businessSelect.value = String(currentBusiness.id);

    updateBusinessInformation();

    return true;
}

function updateBusinessInformation() {
    if (!currentBusiness) return;

    businessInformation.textContent =
        `${currentBusiness.name} · ${currentBusiness.currency_code} · ` +
        `Business ID: ${currentBusiness.id}`;
}

// --------------------------------------------------
// PRODUCT LOADING
// --------------------------------------------------

async function loadProducts() {
    if (!currentBusiness) return;

    productOverview.textContent = "Loading products...";

    const endpoint =
        `/api/businesses/${currentBusiness.id}/products`;

    const response = await apiRequest(endpoint);

    if (handleAuthenticationError(response)) return;

    if (!response.ok) {
        throw new Error(
            response.data?.error || "Could not load products."
        );
    }

    products = response.data.products || [];

    renderProducts();
    updateSupplyProductOptions();
}

function renderProducts() {
    productOverview.replaceChildren();

    if (products.length === 0) {
        productOverview.textContent =
            "No products are registered for this business.";

        return;
    }

    products.forEach(product => {
        const card = createElement("article", "simulation-product-card");

        const heading = createElement(
            "h3",
            "",
            product.name
        );

        const stock = createElement(
            "p",
            "",
            `Stock: ${Number(product.stock_quantity).toLocaleString()} units`
        );

        const cost = createElement(
            "p",
            "",
            `Cost: ${formatMoney(product.cost_price_minor_units)}`
        );

        const selling = createElement(
            "p",
            "",
            `Selling: ${formatMoney(product.selling_price_minor_units)}`
        );

        card.append(heading, stock, cost, selling);

        productOverview.appendChild(card);
    });
}

function updateSupplyProductOptions() {
    const previousValue = supplyProduct.value;

    supplyProduct.replaceChildren();

    const allOption = createElement("option", "", "All Products");

    allOption.value = "0";

    supplyProduct.appendChild(allOption);

    products.forEach(product => {
        const option = createElement(
            "option",
            "",
            `${product.name} · ${product.stock_quantity} units`
        );

        option.value = String(product.id);

        supplyProduct.appendChild(option);
    });

    const exists = Array.from(supplyProduct.options).some(
        option => option.value === previousValue
    );

    supplyProduct.value = exists ? previousValue : "0";
}

// --------------------------------------------------
// EVENT HISTORY
// --------------------------------------------------

function getEventLabel(type) {
    const labels = {
        INFLATION: "Inflation",
        SUPPLY_DISRUPTION: "Supply Disruption"
    };

    return labels[type] || type || "Unknown Event";
}

function formatEventDate(dateText) {
    if (!dateText) return "Unknown date";

    const date = new Date(dateText.replace(" ", "T"));

    if (Number.isNaN(date.getTime())) {
        return dateText;
    }

    return date.toLocaleString();
}

async function loadEvents() {
    if (!currentBusiness) return;

    eventList.textContent = "Loading events...";

    const endpoint =
        `/api/businesses/${currentBusiness.id}/events`;

    const response = await apiRequest(endpoint);

    if (handleAuthenticationError(response)) return;

    if (!response.ok) {
        throw new Error(
            response.data?.error || "Could not load event history."
        );
    }

    events = response.data.events || [];

    renderEvents();

    // Keep the currently selected event visible after refreshing.
    if (
        selectedEventId !== null &&
        events.some(event => event.id === selectedEventId)
    ) {
        await loadEventDetails(selectedEventId);
    } else {
        selectedEventId = null;
        eventDetails.textContent = "Select an event to view its details.";
    }
}

function renderEvents() {
    eventList.replaceChildren();

    if (events.length === 0) {
        eventList.textContent =
            "No economic events have been recorded yet.";

        return;
    }

    events.forEach(event => {
        const button = createElement(
            "button",
            "simulation-event-card",
            ""
        );

        button.type = "button";

        if (event.id === selectedEventId) {
            button.classList.add("selected");
        }

        const heading = createElement(
            "strong",
            "",
            `#${event.id} · ${getEventLabel(event.event_type)}`
        );

        const description = createElement(
            "span",
            "",
            event.description || "No description"
        );

        const date = createElement(
            "small",
            "",
            formatEventDate(event.created_at)
        );

        button.append(heading, description, date);

        button.addEventListener("click", async () => {
            await loadEventDetails(event.id);
        });

        eventList.appendChild(button);
    });
}

// --------------------------------------------------
// EVENT SNAPSHOT DETAILS
// --------------------------------------------------

async function loadEventDetails(eventId) {
    if (!currentBusiness) return;

    selectedEventId = eventId;

    renderEvents();

    eventDetails.textContent = "Loading event details...";

    const endpoint =
        `/api/businesses/${currentBusiness.id}/events/${eventId}/items`;

    const response = await apiRequest(endpoint);

    if (handleAuthenticationError(response)) return;

    if (!response.ok) {
        eventDetails.textContent =
            response.data?.error || "Could not load event details.";

        return;
    }

    const items = response.data.items || [];

    const event = events.find(item => item.id === eventId);

    renderEventDetails(event, items);
}

function renderEventDetails(event, items) {
    eventDetails.replaceChildren();

    if (event) {
        eventDetails.appendChild(
            createElement(
                "h4",
                "",
                `Event #${event.id}: ${getEventLabel(event.event_type)}`
            )
        );

        eventDetails.appendChild(
            createElement(
                "p",
                "",
                event.description || "No description"
            )
        );

        eventDetails.appendChild(
            createElement(
                "p",
                "simulation-help",
                `Date: ${formatEventDate(event.created_at)}`
            )
        );

        eventDetails.appendChild(
            createElement(
                "p",
                "simulation-help",
                `Products affected: ${event.products_affected}`
            )
        );

        eventDetails.appendChild(
            createElement(
                "p",
                "simulation-help",
                `Rate: ${Number(event.rate_percent).toFixed(2)}%`
            )
        );

        if (event.units_lost > 0) {
            eventDetails.appendChild(
                createElement(
                    "p",
                    "simulation-help",
                    `Units lost: ${event.units_lost}`
                )
            );
        }
    }

    if (items.length === 0) {
        eventDetails.appendChild(
            createElement(
                "p",
                "muted",
                "No product snapshots are available for this event."
            )
        );

        return;
    }

    const wrapper = createElement(
        "div",
        "simulation-snapshot-wrapper"
    );

    const table = document.createElement("table");
    table.className = "simulation-snapshot-table";

    const thead = document.createElement("thead");
    const header = document.createElement("tr");

    [
        "Product",
        "Cost Before",
        "Cost After",
        "Selling Before",
        "Selling After",
        "Stock Before",
        "Stock After"
    ].forEach(label => {
        header.appendChild(createElement("th", "", label));
    });

    thead.appendChild(header);

    const tbody = document.createElement("tbody");

    items.forEach(item => {
        const row = document.createElement("tr");

        const productName = createElement(
            "td",
            "",
            item.product_name || "Unknown Product"
        );

        const oldCost = createElement(
            "td",
            "",
            formatMoney(item.old_cost_minor_units)
        );

        const newCost = createElement(
            "td",
            "",
            formatMoney(item.new_cost_minor_units)
        );

        const oldSelling = createElement(
            "td",
            "",
            formatMoney(item.old_selling_minor_units)
        );

        const newSelling = createElement(
            "td",
            "",
            formatMoney(item.new_selling_minor_units)
        );

        const oldStock = createElement(
            "td",
            "",
            Number(item.old_stock).toLocaleString()
        );

        const newStock = createElement(
            "td",
            "",
            Number(item.new_stock).toLocaleString()
        );

        row.append(
            productName,
            oldCost,
            newCost,
            oldSelling,
            newSelling,
            oldStock,
            newStock
        );

        tbody.appendChild(row);
    });

    table.append(thead, tbody);
    wrapper.appendChild(table);

    eventDetails.appendChild(wrapper);
}

// --------------------------------------------------
// APPLY INFLATION
// --------------------------------------------------

inflationForm.addEventListener("submit", async event => {
    event.preventDefault();

    if (!currentBusiness) {
        showMessage("Select a business first.", "error");
        return;
    }

    let rate;

    try {
        rate = validatePercentage(
            inflationRate.value,
            "Inflation rate"
        );
    } catch (error) {
        showMessage(error.message, "error");
        return;
    }

    const passThrough = passToPrice.checked;

    const confirmed = window.confirm(
        `Apply ${rate.toFixed(2)}% inflation to all products in ` +
        `"${currentBusiness.name}"?\n\n` +
        `Selling prices will ${passThrough ? "also increase." : "remain unchanged."}\n\n` +
        `This operation changes your business data and cannot be automatically undone.`
    );

    if (!confirmed) return;

    setButtonLoading(
        applyInflationButton,
        true,
        "Apply Inflation",
        "Applying Inflation..."
    );

    try {
        const endpoint =
            `/api/businesses/${currentBusiness.id}/events/inflation`;

        const response = await apiRequest(endpoint, {
            method: "POST",
            body: JSON.stringify({
                rate_percent: rate,
                pass_to_price: passThrough ? 1 : 0
            })
        });

        if (handleAuthenticationError(response)) return;

        if (!response.ok) {
            throw new Error(
                response.data?.error || "Could not apply inflation."
            );
        }

        showMessage(
            `Inflation applied successfully. ${response.data.changed_count} products affected.`,
            "success"
        );

        inflationForm.reset();

        await refreshSimulationData();

    } catch (error) {
        showMessage(error.message, "error");
    } finally {
        setButtonLoading(
            applyInflationButton,
            false,
            "Apply Inflation",
            "Applying Inflation..."
        );
    }
});

// --------------------------------------------------
// APPLY SUPPLY DISRUPTION
// --------------------------------------------------

supplyForm.addEventListener("submit", async event => {
    event.preventDefault();

    if (!currentBusiness) {
        showMessage("Select a business first.", "error");
        return;
    }

    if (products.length === 0) {
        showMessage("There are no products to affect.", "error");
        return;
    }

    let rate;

    try {
        rate = validatePercentage(
            supplyRate.value,
            "Stock loss percentage"
        );
    } catch (error) {
        showMessage(error.message, "error");
        return;
    }

    const productId = Number(supplyProduct.value);

    const selectedProduct = productId === 0
        ? null
        : products.find(product => product.id === productId);

    if (productId !== 0 && !selectedProduct) {
        showMessage("Select a valid product.", "error");
        return;
    }

    const targetName = selectedProduct
        ? selectedProduct.name
        : "all products";

    const confirmed = window.confirm(
        `Apply a ${rate.toFixed(2)}% supply disruption to ${targetName} ` +
        `in "${currentBusiness.name}"?\n\n` +
        `This will permanently reduce the current stock quantities.\n` +
        `This operation cannot be automatically undone.`
    );

    if (!confirmed) return;

    setButtonLoading(
        applySupplyButton,
        true,
        "Apply Supply Disruption",
        "Applying Disruption..."
    );

    try {
        const endpoint =
            `/api/businesses/${currentBusiness.id}/events/supply-disruption`;

        const response = await apiRequest(endpoint, {
            method: "POST",
            body: JSON.stringify({
                product_id: productId,
                percent_lost: rate
            })
        });

        if (handleAuthenticationError(response)) return;

        if (!response.ok) {
            throw new Error(
                response.data?.error || "Could not apply supply disruption."
            );
        }

        showMessage(
            `Supply disruption applied successfully. ${response.data.units_lost} units lost.`,
            "success"
        );

        supplyRate.value = "";

        await refreshSimulationData();

    } catch (error) {
        showMessage(error.message, "error");
    } finally {
        setButtonLoading(
            applySupplyButton,
            false,
            "Apply Supply Disruption",
            "Applying Disruption..."
        );
    }
});

// --------------------------------------------------
// REFRESH DATA
// --------------------------------------------------

async function refreshSimulationData() {
    await loadProducts();
    await loadEvents();
}

refreshButton.addEventListener("click", async () => {
    refreshButton.disabled = true;
    refreshButton.textContent = "Refreshing...";

    try {
        await loadProducts();

        showMessage("Product information refreshed.", "success");
    } catch (error) {
        showMessage(error.message, "error");
    } finally {
        refreshButton.disabled = false;
        refreshButton.textContent = "Refresh";
    }
});

refreshEventsButton.addEventListener("click", async () => {
    refreshEventsButton.disabled = true;
    refreshEventsButton.textContent = "Loading...";

    try {
        await loadEvents();

        showMessage("Event history refreshed.", "success");
    } catch (error) {
        showMessage(error.message, "error");
    } finally {
        refreshEventsButton.disabled = false;
        refreshEventsButton.textContent = "Refresh History";
    }
});

// --------------------------------------------------
// BUSINESS SWITCHING
// --------------------------------------------------

businessSelect.addEventListener("change", async () => {
    const selected = businesses.find(
        business => String(business.id) === businessSelect.value
    );

    if (!selected) return;

    currentBusiness = selected;

    sessionStorage.setItem(
        SELECTED_BUSINESS_KEY,
        String(selected.id)
    );

    selectedEventId = null;
    events = [];
    products = [];

    updateBusinessInformation();

    showMessage("");

    eventDetails.textContent = "Select an event to view its details.";

    try {
        await refreshSimulationData();
    } catch (error) {
        showMessage(error.message, "error");
    }
});

// --------------------------------------------------
// INITIALIZATION
// --------------------------------------------------

async function initializeSimulation() {
    if (!sessionStorage.getItem("marketmind_token")) {
        window.location.href = "/login.html";
        return;
    }

    try {
        const success = await loadBusinesses();

        if (!success) return;

        await refreshSimulationData();

    } catch (error) {
        showMessage(error.message, "error");

        productOverview.textContent = "Could not load products.";
        eventList.textContent = "Could not load event history.";
    }
}

initializeSimulation();