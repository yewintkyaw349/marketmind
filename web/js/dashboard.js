
import { apiRequest, clearSession } from "./api.js";

async function loadDashboard() {
    const token = sessionStorage.getItem("marketmind_token");

    if (!token) {
        window.location.href = "/login.html";
        return;
    }

    const result = await apiRequest("/api/auth/me");

    if (!result.ok) {
        clearSession();
        window.location.href = "/login.html";
        return;
    }

    const user = result.data.user;

    document.getElementById("welcomeMessage").textContent =
        `Welcome, ${user.username}`;

    document.getElementById("usernameDisplay").textContent =
        user.username;

    document.getElementById("emailDisplay").textContent =
        user.email;

    document.getElementById("userIdDisplay").textContent =
        user.id;
}

loadDashboard();
