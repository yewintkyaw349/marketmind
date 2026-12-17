
const API_BASE = "";

export async function apiRequest(endpoint, options = {}) {
    const token = sessionStorage.getItem("marketmind_token");

    const headers = {
        "Content-Type": "application/json",
        ...options.headers
    };

    if (token) {
        headers.Authorization = `Bearer ${token}`;
    }

    try {
        const response = await fetch(`${API_BASE}${endpoint}`, {
            ...options,
            headers
        });

        const data = await response.json();

        return {
            ok: response.ok,
            status: response.status,
            data
        };
    } catch (error) {
        console.error("API request failed:", error);

        return {
            ok: false,
            status: 0,
            data: {
                error: "Unable to connect to MarketMind. Check that the server is running."
            }
        };
    }
}

export function saveSession(data) {
    if (data && data.token) {
        sessionStorage.setItem("marketmind_token", data.token);
        sessionStorage.setItem("marketmind_user", JSON.stringify(data.user));
    }
}

export function clearSession() {
    sessionStorage.removeItem("marketmind_token");
    sessionStorage.removeItem("marketmind_user");
}

export function getSavedUser() {
    try {
        const user = sessionStorage.getItem("marketmind_user");
        return user ? JSON.parse(user) : null;
    } catch {
        return null;
    }
}
