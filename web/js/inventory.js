import { apiRequest, clearSession } from "./api.js";

// --------------------------------------------------
// CONFIGURATION
// --------------------------------------------------

const SELECTED_BUSINESS_KEY = "marketmind_business_id";

const LOW_STOCK_THRESHOLD = 10;

// Fallback digits per currency when a business has no minor_unit_digits.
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

const productForm = document.getElementById("productForm");
const productMessage = document.getElementById("productMessage");

const productList = document.getElementById("productList");

const productSearch = document.getElementById("productSearch");
const stockFilter = document.getElementById("stockFilter");

const refreshButton = document.getElementById("refreshButton");

const addProductButton = document.getElementById("addProductButton");

const productCount = document.getElementById("productCount");
const totalStock = document.getElementById("totalStock");
const lowStockCount = document.getElementById("lowStockCount");
const inventoryValue = document.getElementById("inventoryValue");

// Stock history elements
const stockHistoryList = document.getElementById("stockHistoryList");
const historyProductFilter = document.getElementById("historyProductFilter");
const historyTypeFilter = document.getElementById("historyTypeFilter");
const historyReasonFilter = document.getElementById("historyReasonFilter");

// Remove stock dialog elements
const removeStockDialog = document.getElementById("removeStockDialog");
const removeStockForm = document.getElementById("removeStockForm");
const removalProductInformation = document.getElementById("removalProductInformation");
const removalQuantity = document.getElementById("removalQuantity");
const removalReason = document.getElementById("removalReason");
const removalNote = document.getElementById("removalNote");
const cancelRemovalButton = document.getElementById("cancelRemovalButton");
const confirmRemovalButton = document.getElementById("confirmRemovalButton");

// --------------------------------------------------
// APPLICATION STATE
// --------------------------------------------------

let businesses = [];
let currentBusiness = null;
let products = [];

let stockMovements = [];
let selectedRemovalProductId = null;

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
// CURRENCY HELPERS
// --------------------------------------------------

function getCurrencyDigits() {
    if (currentBusiness?.minor_unit_digits !== undefined) {
        return currentBusiness.minor_unit_digits;
    }

    if (currentBusiness?.currency_code) {
        const digits = CURRENCY_DIGITS[currentBusiness.currency_code];

        if (digits !== undefined) {
            return digits;
        }
    }

    return 2;
}

function convertToMinorUnits(value) {
    const digits = getCurrencyDigits();

    const input = String(value).trim();

    const pattern = digits === 0
        ? /^\d+$/
        : new RegExp(`^\\d+(?:\\.\\d{1,${digits}})?$`);

    if (!pattern.test(input)) {
        throw new Error(
            `Enter a valid amount with at most ${digits} decimal places.`
        );
    }

    const parts = input.split(".");

    const whole = BigInt(parts[0]);

    const fraction = digits === 0
        ? 0n
        : BigInt((parts[1] || "").padEnd(digits, "0"));

    const multiplier = 10n ** BigInt(digits);

    const result = whole * multiplier + fraction;

    if (result > BigInt(Number.MAX_SAFE_INTEGER)) {
        throw new Error("Amount is too large.");
    }

    return Number(result);
}

function formatMoney(minorUnits) {
    const digits = getCurrencyDigits();

    const amount = minorUnits / Math.pow(10, digits);

    const currencyCode = currentBusiness?.currency_code || "USD";

    return new Intl.NumberFormat(undefined, {
        style: "currency",
        currency: currencyCode,
        minimumFractionDigits: digits,
        maximumFractionDigits: digits
    }).format(amount);
}

function updatePriceInputPrecision() {
    const step = getPriceStep();

    document.getElementById("costPrice").step = step;
    document.getElementById("sellingPrice").step = step;
}

// --------------------------------------------------
// MESSAGES
// --------------------------------------------------

function showMessage(message, type = "") {
    productMessage.textContent = message;
    productMessage.className = `message ${type}`;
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
        const option = document.createElement("option");

        option.value = "";
        option.textContent = "No businesses available";

        businessSelect.appendChild(option);

        currentBusiness = null;

        businessInformation.textContent =
            "Create a business before managing inventory.";

        productList.textContent = "No business selected.";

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
        const option = document.createElement("option");

        option.value = business.id;
        option.textContent =
            `${business.name} (${business.currency_code})`;

        businessSelect.appendChild(option);
    });

    businessSelect.value = String(currentBusiness.id);

    updateBusinessInformation();

    updatePriceInputPrecision();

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

    productList.textContent = "Loading products...";

    const endpoint =
        `/api/businesses/${currentBusiness.id}/products`;

    const response = await apiRequest(endpoint);

    if (handleAuthenticationError(response)) {
        return;
    }

    if (!response.ok) {
        productList.textContent =
            response.data?.error || "Could not load products.";

        return;
    }

    products = response.data.products || [];

    updateStatistics();
    renderProducts();

    await loadStockHistory();
}

// --------------------------------------------------
// STATISTICS
// --------------------------------------------------

function updateStatistics() {
    const count = products.length;

    const units = products.reduce(
        (total, product) => total + product.stock_quantity,
        0
    );

    const lowStock = products.filter(
        product => product.stock_quantity < LOW_STOCK_THRESHOLD
    ).length;

    const value = products.reduce(
        (total, product) =>
            total +
            product.cost_price_minor_units * product.stock_quantity,
        0
    );

    productCount.textContent = count.toLocaleString();

    totalStock.textContent = units.toLocaleString();

    lowStockCount.textContent = lowStock.toLocaleString();

    inventoryValue.textContent = formatMoney(value);
}

// --------------------------------------------------
// PRODUCT RENDERING
// --------------------------------------------------

function createElement(tag, className, text) {
    const element = document.createElement(tag);

    if (className) {
        element.className = className;
    }

    if (text !== undefined) {
        element.textContent = text;
    }

    return element;
}

function renderProducts() {
    const search = productSearch.value.trim().toLowerCase();

    const filter = stockFilter.value;

    const filteredProducts = products.filter(product => {
        const matchesSearch =
            product.name.toLowerCase().includes(search);

        const isLow =
            product.stock_quantity < LOW_STOCK_THRESHOLD;

        const matchesFilter =
            filter === "all" ||
            (filter === "low" && isLow) ||
            (filter === "healthy" && !isLow);

        return matchesSearch && matchesFilter;
    });

    productList.replaceChildren();

    if (filteredProducts.length === 0) {
        productList.textContent =
            products.length === 0
                ? "No products yet. Add your first product above."
                : "No products match your search or filter.";

        return;
    }

    filteredProducts.forEach(product => {
        productList.appendChild(createProductCard(product));
    });
}

function createProductCard(product) {
    const card = createElement("article", "product-card");

    const isLow =
        product.stock_quantity < LOW_STOCK_THRESHOLD;

    if (isLow) {
        card.classList.add("low-stock");
    }

    // Product heading

    const heading = createElement("div", "product-card-header");

    const titleArea = createElement("div");

    const name = createElement("h3", "", product.name);

    const id = createElement(
        "p",
        "product-id",
        `Product ID: ${product.id}`
    );

    titleArea.append(name, id);

    const stockBadge = createElement(
        "span",
        isLow ? "stock-badge low" : "stock-badge healthy",
        isLow ? "LOW STOCK" : "IN STOCK"
    );

    heading.append(titleArea, stockBadge);

    // Product information

    const information = createElement(
        "div",
        "product-information"
    );

    information.append(
        createElement(
            "div",
            "product-information-item",
            `Cost: ${formatMoney(product.cost_price_minor_units)}`
        ),
        createElement(
            "div",
            "product-information-item",
            `Selling: ${formatMoney(product.selling_price_minor_units)}`
        ),
        createElement(
            "div",
            "product-information-item",
            `Stock: ${product.stock_quantity} units`
        )
    );

    // Edit prices

    const editForm = document.createElement("form");
    editForm.className = "product-action-form";

    const editTitle = createElement("h4", "", "Update Prices");

    const costInput = document.createElement("input");

    costInput.type = "number";
    costInput.min = "0";
    costInput.step = getPriceStep();
    costInput.value = minorUnitsToInput(
        product.cost_price_minor_units
    );

    costInput.required = true;
    costInput.setAttribute("aria-label", "New cost price");

    const sellingInput = document.createElement("input");

    sellingInput.type = "number";
    sellingInput.min = "0";
    sellingInput.step = getPriceStep();
    sellingInput.value = minorUnitsToInput(
        product.selling_price_minor_units
    );

    sellingInput.required = true;
    sellingInput.setAttribute("aria-label", "New selling price");

    const editButton = createElement(
        "button",
        "secondary-button",
        "Save Prices"
    );

    editButton.type = "submit";

    editForm.append(
        editTitle,
        createElement("label", "", "Cost Price"),
        costInput,
        createElement("label", "", "Selling Price"),
        sellingInput,
        editButton
    );

    editForm.addEventListener("submit", async event => {
        event.preventDefault();

        await updateProductPrices(
            product.id,
            costInput.value,
            sellingInput.value,
            editButton
        );
    });

    // Restock

    const restockForm = document.createElement("form");
    restockForm.className = "product-action-form";

    const restockTitle = createElement("h4", "", "Restock");

    const quantityInput = document.createElement("input");

    quantityInput.type = "number";
    quantityInput.min = "1";
    quantityInput.step = "1";
    quantityInput.placeholder = "Units to add";
    quantityInput.required = true;

    quantityInput.setAttribute("aria-label", "Restock quantity");

    const restockButton = createElement(
        "button",
        "primary-button",
        "Add Stock"
    );

    restockButton.type = "submit";

    restockForm.append(
        restockTitle,
        quantityInput,
        restockButton
    );

    restockForm.addEventListener("submit", async event => {
        event.preventDefault();

        await restockProduct(
            product.id,
            quantityInput.value,
            restockButton
        );
    });

    // Remove stock

    const removalArea = createElement("div", "product-delete-area");

    const removeButton = createElement(
        "button",
        "danger-button",
        "Remove Stock"
    );

    removeButton.type = "button";

    removeButton.disabled = product.stock_quantity <= 0;

    removeButton.addEventListener("click", () => {
        openRemoveStockDialog(product);
    });

    removalArea.appendChild(removeButton);

    // Delete

    const deleteArea = createElement("div", "product-delete-area");

    const deleteButton = createElement(
        "button",
        "danger-button",
        "Delete Product"
    );

    deleteButton.type = "button";

    deleteButton.addEventListener("click", async () => {
        await deleteProduct(product, deleteButton);
    });

    deleteArea.appendChild(deleteButton);

    card.append(
        heading,
        information,
        editForm,
        restockForm,
        removalArea,
        deleteArea
    );

    return card;
}

// --------------------------------------------------
// PRICE HELPERS
// --------------------------------------------------

function getPriceStep() {
    const digits = getCurrencyDigits();

    return digits === 0
        ? "1"
        : `0.${"0".repeat(digits - 1)}1`;
}

function minorUnitsToInput(minorUnits) {
    const digits = getCurrencyDigits();

    return (minorUnits / Math.pow(10, digits)).toFixed(digits);
}

// --------------------------------------------------
// ADD PRODUCT
// --------------------------------------------------

productForm.addEventListener("submit", async event => {
    event.preventDefault();

    if (!currentBusiness) return;

    const name = document.getElementById("productName").value.trim();

    const cost = document.getElementById("costPrice").value;

    const selling = document.getElementById("sellingPrice").value;

    const stock = document.getElementById("startingStock").value;

    if (!name) {
        showMessage("Product name cannot be empty.", "error");
        return;
    }

    if (!/^\d+$/.test(stock) || !Number.isSafeInteger(Number(stock))) {
        showMessage("Enter a valid whole-number stock quantity.", "error");
        return;
    }

    let costMinor;
    let sellingMinor;

    try {
        costMinor = convertToMinorUnits(cost);
        sellingMinor = convertToMinorUnits(selling);
    } catch (error) {
        showMessage(error.message, "error");
        return;
    }

    addProductButton.disabled = true;
    addProductButton.textContent = "Adding...";

    try {
        const endpoint =
            `/api/businesses/${currentBusiness.id}/products`;

        const response = await apiRequest(endpoint, {
            method: "POST",
            body: JSON.stringify({
                name,
                cost_price_minor_units: costMinor,
                selling_price_minor_units: sellingMinor,
                stock_quantity: Number(stock)
            })
        });

        if (handleAuthenticationError(response)) return;

        if (!response.ok) {
            throw new Error(
                response.data?.error || "Could not add product."
            );
        }

        productForm.reset();

        document.getElementById("startingStock").value = "0";

        showMessage("Product added successfully.", "success");

        await loadProducts();
    } catch (error) {
        showMessage(error.message, "error");
    } finally {
        addProductButton.disabled = false;
        addProductButton.textContent = "Add Product";
    }
});

// --------------------------------------------------
// UPDATE PRODUCT PRICES
// --------------------------------------------------

async function updateProductPrices(
    productId,
    cost,
    selling,
    button
) {
    let costMinor;
    let sellingMinor;

    try {
        costMinor = convertToMinorUnits(cost);
        sellingMinor = convertToMinorUnits(selling);
    } catch (error) {
        showMessage(error.message, "error");
        return;
    }

    button.disabled = true;
    button.textContent = "Saving...";

    try {
        const endpoint =
            `/api/businesses/${currentBusiness.id}/products/${productId}`;

        const response = await apiRequest(endpoint, {
            method: "PUT",
            body: JSON.stringify({
                cost_price_minor_units: costMinor,
                selling_price_minor_units: sellingMinor
            })
        });

        if (handleAuthenticationError(response)) return;

        if (!response.ok) {
            throw new Error(
                response.data?.error || "Could not update product."
            );
        }

        showMessage("Product prices updated.", "success");

        await loadProducts();
    } catch (error) {
        showMessage(error.message, "error");
    } finally {
        button.disabled = false;
        button.textContent = "Save Prices";
    }
}

// --------------------------------------------------
// REMOVE STOCK
// --------------------------------------------------

function openRemoveStockDialog(product) {
    selectedRemovalProductId = product.id;

    removalProductInformation.textContent =
        `${product.name} · Available stock: ${product.stock_quantity} units`;

    removalQuantity.value = "";
    removalQuantity.max = String(product.stock_quantity);

    removalReason.value = "DAMAGED";
    removalNote.value = "";

    confirmRemovalButton.disabled = false;
    confirmRemovalButton.textContent = "Confirm Removal";

    removeStockDialog.showModal();
}

cancelRemovalButton.addEventListener("click", () => {
    removeStockDialog.close();
});

removeStockForm.addEventListener("submit", async event => {
    event.preventDefault();

    if (!currentBusiness || selectedRemovalProductId === null) {
        return;
    }

    const product = products.find(
        item => item.id === selectedRemovalProductId
    );

    if (!product) {
        showMessage("Product could not be found.", "error");
        removeStockDialog.close();
        return;
    }

    const quantityText = removalQuantity.value;

    if (!/^[1-9]\d*$/.test(quantityText)) {
        showMessage(
            "Removal quantity must be a positive whole number.",
            "error"
        );
        return;
    }

    const quantity = Number(quantityText);

    if (!Number.isSafeInteger(quantity) || quantity > 2147483647) {
        showMessage("Removal quantity is too large.", "error");
        return;
    }

    if (quantity > product.stock_quantity) {
        showMessage(
            `Only ${product.stock_quantity} units are available.`,
            "error"
        );
        return;
    }

    const reason = removalReason.value;

    const validReasons = [
        "DAMAGED",
        "EXPIRED",
        "LOST",
        "OTHER"
    ];

    if (!validReasons.includes(reason)) {
        showMessage("Select a valid removal reason.", "error");
        return;
    }

    const note = removalNote.value.trim();

    confirmRemovalButton.disabled = true;
    confirmRemovalButton.textContent = "Removing...";

    try {
        const endpoint =
            `/api/businesses/${currentBusiness.id}/products/` +
            `${selectedRemovalProductId}/remove-stock`;

        const response = await apiRequest(endpoint, {
            method: "POST",
            body: JSON.stringify({
                quantity,
                reason,
                note
            })
        });

        if (handleAuthenticationError(response)) return;

        if (!response.ok) {
            throw new Error(
                response.data?.error || "Could not remove stock."
            );
        }

        removeStockDialog.close();
        removeStockForm.reset();

        selectedRemovalProductId = null;

        showMessage(
            `${quantity} units removed successfully.`,
            "success"
        );

        await loadProducts();
    } catch (error) {
        showMessage(error.message, "error");
    } finally {
        confirmRemovalButton.disabled = false;
        confirmRemovalButton.textContent = "Confirm Removal";
    }
});

// --------------------------------------------------
// RESTOCK PRODUCT
// --------------------------------------------------

async function restockProduct(productId, quantity, button) {
    if (!/^[1-9]\d*$/.test(String(quantity))) {
        showMessage("Restock quantity must be a positive whole number.", "error");
        return;
    }

    const units = Number(quantity);

    if (!Number.isSafeInteger(units) || units > 2147483647) {
        showMessage("Restock quantity is too large.", "error");
        return;
    }

    button.disabled = true;
    button.textContent = "Restocking...";

    try {
        const endpoint =
            `/api/businesses/${currentBusiness.id}/products/${productId}/restock`;

        const response = await apiRequest(endpoint, {
            method: "POST",
            body: JSON.stringify({
                quantity: units
            })
        });

        if (handleAuthenticationError(response)) return;

        if (!response.ok) {
            throw new Error(
                response.data?.error || "Could not restock product."
            );
        }

        showMessage("Stock updated successfully.", "success");

        await loadProducts();
    } catch (error) {
        showMessage(error.message, "error");
    } finally {
        button.disabled = false;
        button.textContent = "Add Stock";
    }
}

// --------------------------------------------------
// DELETE PRODUCT
// --------------------------------------------------

async function deleteProduct(product, button) {
    const confirmed = window.confirm(
        `Are you sure you want to delete "${product.name}"?`
    );

    if (!confirmed) return;

    button.disabled = true;
    button.textContent = "Deleting...";

    try {
        const endpoint =
            `/api/businesses/${currentBusiness.id}/products/${product.id}`;

        const response = await apiRequest(endpoint, {
            method: "DELETE"
        });

        if (handleAuthenticationError(response)) return;

        if (!response.ok) {
            throw new Error(
                response.data?.error || "Could not delete product."
            );
        }

        showMessage("Product deleted successfully.", "success");

        await loadProducts();
    } catch (error) {
        showMessage(error.message, "error");
    } finally {
        button.disabled = false;
        button.textContent = "Delete Product";
    }
}


// --------------------------------------------------
// STOCK MOVEMENT HISTORY
// --------------------------------------------------

async function loadStockHistory() {
    if (!currentBusiness) return;

    stockHistoryList.textContent = "Loading stock history...";

    const endpoint =
        `/api/businesses/${currentBusiness.id}/stock-movements`;

    try {
        const response = await apiRequest(endpoint);

        if (handleAuthenticationError(response)) return;

        if (!response.ok) {
            throw new Error(
                response.data?.error || "Could not load stock history."
            );
        }

        stockMovements = response.data.movements || [];

        updateHistoryProductFilter();
        renderStockHistory();

    } catch (error) {
        stockHistoryList.textContent = error.message;
    }
}

// Populate the product filter

function updateHistoryProductFilter() {
    const previousValue = historyProductFilter.value;

    historyProductFilter.replaceChildren();

    const allOption = createElement(
        "option",
        "",
        "All Products"
    );

    allOption.value = "all";
    historyProductFilter.appendChild(allOption);

    products.forEach(product => {
        const option = createElement(
            "option",
            "",
            product.name
        );

        option.value = String(product.id);
        historyProductFilter.appendChild(option);
    });

    const stillExists = Array.from(
        historyProductFilter.options
    ).some(option => option.value === previousValue);

    historyProductFilter.value =
        stillExists ? previousValue : "all";
}

// Convert movement types into readable labels

function getMovementLabel(type) {
    const labels = {
        INITIAL: "Initial Stock",
        RESTOCK: "Restock",
        REMOVAL: "Removal",
        SALE: "Sale",
        RETURN: "Return",
        ADJUSTMENT: "Adjustment"
    };

    return labels[type] || type || "Unknown";
}

// Convert removal reasons into readable labels

function getReasonLabel(reason) {
    const labels = {
        DAMAGED: "Damaged",
        EXPIRED: "Expired",
        LOST: "Lost",
        OTHER: "Other"
    };

    return labels[reason] || reason || "—";
}

// Render movement history

function renderStockHistory() {
    const productFilter = historyProductFilter.value;
    const typeFilter = historyTypeFilter.value;
    const reasonFilter = historyReasonFilter.value;

    const filteredRecords = stockMovements.filter(record => {
        const matchesProduct =
            productFilter === "all" ||
            String(record.product_id) === productFilter;

        const matchesType =
            typeFilter === "all" ||
            record.movement_type === typeFilter;

        const matchesReason =
            reasonFilter === "all" ||
            record.reason === reasonFilter;

        return matchesProduct && matchesType && matchesReason;
    });

    stockHistoryList.replaceChildren();

    if (filteredRecords.length === 0) {
        stockHistoryList.textContent =
            stockMovements.length === 0
                ? "No stock movements have been recorded yet."
                : "No history records match your filters.";

        return;
    }

    const table = document.createElement("table");
    table.className = "stock-history-table";

    const thead = document.createElement("thead");
    const headerRow = document.createElement("tr");

    [
        "Date",
        "Product",
        "Movement Type",
        "Quantity",
        "Stock Balance",
        "Unit Cost",
        "Total Value",
        "Reason",
        "Note"
    ].forEach(label => {
        headerRow.appendChild(
            createElement("th", "", label)
        );
    });

    thead.appendChild(headerRow);

    const tbody = document.createElement("tbody");

    filteredRecords.forEach(record => {
        const row = document.createElement("tr");

        // Date
        const date = createElement(
            "td",
            "",
            record.created_at || "—"
        );

        // Product
        const productName = createElement(
            "td",
            "",
            record.product_name || "Unknown Product"
        );

        // Movement type
        const movementType = createElement(
            "td",
            "",
            getMovementLabel(record.movement_type)
        );

        // Quantity and direction
        const isIncoming = record.direction === "IN";

        const quantityText = isIncoming
            ? `+${record.quantity} units`
            : `−${record.quantity} units`;

        const quantity = createElement(
            "td",
            isIncoming
                ? "history-movement history-movement-in"
                : "history-movement history-movement-out",
            quantityText
        );

        // Stock before and after movement
        const balance = createElement(
            "td",
            "history-balance",
            `${record.old_stock} → ${record.new_stock}`
        );

        // Unit cost
        const unitCost = createElement(
            "td",
            "",
            formatMoney(record.unit_cost_minor_units)
        );

        // Total movement value
        const totalValue = createElement(
            "td",
            "",
            formatMoney(record.value_minor_units)
        );

        // Reason
        const reason = createElement(
            "td",
            "",
            getReasonLabel(record.reason)
        );

        // Optional note
        const note = createElement(
            "td",
            "",
            record.note || "—"
        );

        row.append(
            date,
            productName,
            movementType,
            quantity,
            balance,
            unitCost,
            totalValue,
            reason,
            note
        );

        tbody.appendChild(row);
    });

    table.append(thead, tbody);

    const wrapper = createElement(
        "div",
        "stock-history-table-wrapper"
    );

    wrapper.appendChild(table);
    stockHistoryList.appendChild(wrapper);
}

// History filters

historyProductFilter.addEventListener(
    "change",
    renderStockHistory
);

historyTypeFilter.addEventListener(
    "change",
    renderStockHistory
);

historyReasonFilter.addEventListener(
    "change",
    renderStockHistory
);


// --------------------------------------------------
// BUSINESS SWITCHING
// --------------------------------------------------

businessSelect.addEventListener("change", async () => {
    const businessId = businessSelect.value;

    const selected = businesses.find(
        business => String(business.id) === businessId
    );

    if (!selected) return;

    currentBusiness = selected;

    sessionStorage.setItem(
        SELECTED_BUSINESS_KEY,
        String(selected.id)
    );

    updateBusinessInformation();

    updatePriceInputPrecision();

    await loadProducts();
});

// --------------------------------------------------
// SEARCH AND FILTER
// --------------------------------------------------

productSearch.addEventListener("input", renderProducts);

stockFilter.addEventListener("change", renderProducts);

// --------------------------------------------------
// REFRESH
// --------------------------------------------------

refreshButton.addEventListener("click", async () => {
    refreshButton.disabled = true;
    refreshButton.textContent = "Refreshing...";

    try {
        await loadProducts();
    } catch (error) {
        showMessage(error.message, "error");
    } finally {
        refreshButton.disabled = false;
        refreshButton.textContent = "Refresh";
    }
});

// --------------------------------------------------
// INITIALIZATION
// --------------------------------------------------

async function initializeInventory() {
    if (!sessionStorage.getItem("marketmind_token")) {
        window.location.href = "/login.html";
        return;
    }

    try {
        const success = await loadBusinesses();

        if (!success) return;

        await loadProducts();
    } catch (error) {
        productList.textContent = error.message;
    }
}

initializeInventory();