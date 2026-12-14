import "./app-shell.js";

import {
    apiRequest,
    saveSession,
    clearSession
} from "./api.js";

const loginForm = document.getElementById("loginForm");
const registerForm = document.getElementById("registerForm");
const logoutButton = document.getElementById("logoutButton");

function showMessage(elementId, message, type = "error") {
    const element = document.getElementById(elementId);

    if (!element) return;

    element.textContent = message;
    element.className = `message ${type}`;
}

function setLoading(button, loading, originalText) {
    button.disabled = loading;
    button.textContent = loading ? "Please wait..." : originalText;
}

// LOGIN
if (loginForm) {
    loginForm.addEventListener("submit", async (event) => {
        event.preventDefault();

        const button = loginForm.querySelector("button[type='submit']");
        const originalText = button.textContent;

        const username = document.getElementById("username").value.trim();
        const password = document.getElementById("password").value;

        if (!username || !password) {
            showMessage("formMessage", "Please enter your username and password.");
            return;
        }

        setLoading(button, true, originalText);

        const result = await apiRequest("/api/auth/login", {
            method: "POST",
            body: JSON.stringify({ username, password })
        });

        setLoading(button, false, originalText);

        if (!result.ok) {
            showMessage(
                "formMessage",
                result.data.error || "Login failed."
            );
            return;
        }

        saveSession(result.data);
        window.location.href = "/dashboard.html";
    });
}

// REGISTER
if (registerForm) {
    registerForm.addEventListener("submit", async (event) => {
        event.preventDefault();

        const button = registerForm.querySelector("button[type='submit']");
        const originalText = button.textContent;

        const username = document.getElementById("username").value.trim();
        const email = document.getElementById("email").value.trim();
        const password = document.getElementById("password").value;
        const confirmPassword = document.getElementById("confirmPassword").value;

        if (!username || !email || !password || !confirmPassword) {
            showMessage("formMessage", "Please complete every field.");
            return;
        }

        if (password !== confirmPassword) {
            showMessage("formMessage", "Passwords do not match.");
            return;
        }

        if (password.length < 12) {
            showMessage("formMessage", "Password must contain at least 12 characters.");
            return;
        }

        setLoading(button, true, originalText);

        const result = await apiRequest("/api/auth/register", {
            method: "POST",
            body: JSON.stringify({ username, email, password })
        });

        setLoading(button, false, originalText);

        if (!result.ok) {
            showMessage(
                "formMessage",
                result.data.error || "Registration failed."
            );
            return;
        }

        saveSession(result.data);
        window.location.href = "/dashboard.html";
    });
}

// LOGOUT
if (logoutButton) {
    logoutButton.addEventListener("click", async () => {
        logoutButton.disabled = true;
        logoutButton.textContent = "Logging out...";

        const result = await apiRequest("/api/auth/logout", {
            method: "POST"
        });

        // Clear the local session even if the server request fails.
        clearSession();

        if (!result.ok && result.status !== 401) {
            console.warn("Server logout could not be confirmed.");
        }

        window.location.href = "/login.html";
    });
}
