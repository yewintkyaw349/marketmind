import { apiRequest, clearSession } from "./api.js";
const businessList = document.getElementById("businessList");
const businessForm = document.getElementById("businessForm");
const businessMessage = document.getElementById("businessMessage");
const selectedBusinessDisplay = document.getElementById(
    "selectedBusinessDisplay"
);
const inventoryLink = document.getElementById("inventoryLink");

const currencyCodeInput = document.getElementById("currencyCode");
const startingCapitalInput = document.getElementById("startingCapital");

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


/*
 * Display messages to the user.
 */
function showBusinessMessage(message, type) {
    businessMessage.textContent = message;
    businessMessage.className = `business-message ${type}`;
}


/*
 * Convert a decimal amount into integer minor units.
 *
 * Example:
 * THB 100.50 -> 10050
 * JPY 100    -> 100
 * KWD 10.125 -> 10125
 */
function convertToMinorUnits(amount, currency) {
    const digits = CURRENCY_DIGITS[currency];

    if (digits === undefined) {
        throw new Error("Unsupported currency.");
    }

    const value = String(amount).trim();

    const pattern = digits === 0
        ? /^\d+$/
        : new RegExp(`^\\d+(?:\\.\\d{1,${digits}})?$`);

    if (!pattern.test(value)) {
        throw new Error(
            `Enter a valid amount with at most ${digits} decimal places.`
        );
    }

    const parts = value.split(".");
    const whole = BigInt(parts[0]);

    const fraction = digits === 0
        ? 0n
        : BigInt((parts[1] || "").padEnd(digits, "0"));

    const multiplier = 10n ** BigInt(digits);

    const minorUnits = whole * multiplier + fraction;

    if (minorUnits > BigInt(Number.MAX_SAFE_INTEGER)) {
        throw new Error("Amount is too large.");
    }

    return Number(minorUnits);
}


/*
 * Format minor units as a readable currency amount.
 */
function formatMoney(minorUnits, currency, digits) {
    const amount = minorUnits / Math.pow(10, digits);

    return new Intl.NumberFormat(undefined, {
        style: "currency",
        currency: currency
    }).format(amount);
}


/*
 * Display one business.
 */
function createBusinessCard(business, selectedId) {
    const card = document.createElement("article");
    card.className = "business-item";

    if (Number(business.id) === Number(selectedId)) {
        card.classList.add("selected");
    }

    const isSelected = Number(business.id) === Number(selectedId);
    const money = (value) => formatMoney(
        value,
        business.currency_code,
        business.minor_unit_digits
    );

    const head = document.createElement("div");
    head.className = "business-item-head";

    const avatar = document.createElement("span");
    avatar.className = "avatar";
    avatar.textContent = (business.name || "?").trim().charAt(0).toUpperCase();

    const nameBlock = document.createElement("div");
    nameBlock.className = "business-item-name";

    const title = document.createElement("h3");
    title.textContent = business.name;

    const meta = document.createElement("small");
    meta.textContent = `ID ${business.id} · ${business.currency_code}`;

    nameBlock.append(title, meta);
    head.append(avatar, nameBlock);

    if (isSelected) {
        const badge = document.createElement("span");
        badge.className = "badge green";
        badge.textContent = "● Active";
        head.append(badge);
    }

    const stats = document.createElement("div");
    stats.className = "business-item-stats";

    const startStat = document.createElement("div");
    startStat.innerHTML = "<small>Starting capital</small><strong></strong>";
    startStat.querySelector("strong").textContent =
        money(business.starting_capital_minor_units);

    const currentStat = document.createElement("div");
    currentStat.innerHTML = "<small>Current capital</small><strong></strong>";
    currentStat.querySelector("strong").textContent =
        money(business.current_capital_minor_units);

    stats.append(startStat, currentStat);

    const actions = document.createElement("div");
    actions.className = "business-item-actions";

    if (isSelected) {
        const open = document.createElement("a");
        open.className = "secondary-button";
        open.href = "/dashboard.html";
        open.textContent = "Open dashboard →";
        actions.append(open);
    } else {
        const button = document.createElement("button");
        button.type = "button";
        button.className = "primary-button";
        button.textContent = "Select business";
        button.addEventListener("click", () => {
            selectBusiness(business);
        });
        actions.append(button);
    }

    card.append(head, stats, actions);

    return card;
}


/*
 * Select a business and persist its ID for this browser session.
 */
function selectBusiness(business) {
    sessionStorage.setItem(
        SELECTED_BUSINESS_KEY,
        String(business.id)
    );

    updateSelectedBusinessDisplay(business);
    loadBusinesses();
}


/*
 * Display currently selected business.
 */
function updateSelectedBusinessDisplay(business) {
    if (!business) {
        selectedBusinessDisplay.textContent = "No business selected.";
        inventoryLink.hidden = true;
        return;
    }

    selectedBusinessDisplay.textContent =
        `${business.name} (${business.currency_code})`;

    inventoryLink.hidden = false;
}


/*
 * Load all businesses belonging to the authenticated user.
 */
async function loadBusinesses() {
    businessList.textContent = "Loading businesses...";

    try {
        const response = await apiRequest("/api/businesses", {
            method: "GET"
        });

        if (!response.ok) {
            if (response.status === 401) {
                clearSession();
                window.location.href = "login.html";
                return;
            }

            throw new Error(
                response.data?.error || "Could not load businesses."
            );
        }

        const businesses = response.data.businesses || [];

        businessList.replaceChildren();

        if (businesses.length === 0) {
            businessList.textContent =
                "You have not created a business yet.";
            updateSelectedBusinessDisplay(null);
            return;
        }

        let selectedId = sessionStorage.getItem(
            SELECTED_BUSINESS_KEY
        );

        let selectedBusiness = businesses.find(
            business => Number(business.id) === Number(selectedId)
        );

        /*
         * If the saved selection no longer exists,
         * select the first available business.
         */
        if (!selectedBusiness) {
            selectedBusiness = businesses[0];

            sessionStorage.setItem(
                SELECTED_BUSINESS_KEY,
                String(selectedBusiness.id)
            );

            selectedId = String(selectedBusiness.id);
        }

        updateSelectedBusinessDisplay(selectedBusiness);

        businesses.forEach(business => {
            const card = createBusinessCard(business, selectedId);
            businessList.appendChild(card);
        });

    } catch (error) {
        businessList.textContent = error.message;
    }
}


/*
 * Create a business.
 */
businessForm.addEventListener("submit", async event => {
    event.preventDefault();

    const name = document.getElementById("businessName").value.trim();
    const currency = currencyCodeInput.value;
    const amount = startingCapitalInput.value;

    if (!name) {
        showBusinessMessage("Enter a business name.", "error");
        return;
    }

    let minorUnits;

    try {
        minorUnits = convertToMinorUnits(amount, currency);
    } catch (error) {
        showBusinessMessage(error.message, "error");
        return;
    }

    const button = document.getElementById("createBusinessButton");

    button.disabled = true;
    button.textContent = "Creating...";

    try {
        const response = await apiRequest("/api/businesses", {
            method: "POST",
            headers: {
                "Content-Type": "application/json"
            },
            body: JSON.stringify({
                name: name,
                starting_capital_minor_units: minorUnits,
                currency_code: currency
            })
        });

        if (!response.ok) {
            if (response.status === 401) {
                clearSession();
                window.location.href = "login.html";
                return;
            }

            throw new Error(
                response.data?.error || "Business creation failed."
            );
        }

        const business = response.data.business;

        showBusinessMessage(
            `${business.name} was created successfully.`,
            "success"
        );

        businessForm.reset();

        startingCapitalInput.value = "10000";
        currencyCodeInput.value = "THB";

        selectBusiness(business);

    } catch (error) {
        showBusinessMessage(error.message, "error");
    } finally {
        button.disabled = false;
        button.textContent = "Create Business";
    }
});


/*
 * Adjust input precision when currency changes.
 */
currencyCodeInput.addEventListener("change", () => {
    const digits = CURRENCY_DIGITS[currencyCodeInput.value];

    startingCapitalInput.step =
        digits === 0 ? "1" : `0.${"0".repeat(digits - 1)}1`;
});


/*
 * Initialize page.
 */
document.addEventListener("DOMContentLoaded", loadBusinesses);
