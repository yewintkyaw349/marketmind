
PRAGMA foreign_keys = ON;

-- USER ACCOUNTS
CREATE TABLE IF NOT EXISTS users (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    username TEXT NOT NULL UNIQUE,
    email TEXT NOT NULL UNIQUE,
    password_hash TEXT NOT NULL,
    created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP
);

-- BUSINESSES
CREATE TABLE IF NOT EXISTS businesses (
    id INTEGER PRIMARY KEY AUTOINCREMENT,

    owner_user_id INTEGER NOT NULL,

    name TEXT NOT NULL,

    starting_capital_cents INTEGER NOT NULL
        CHECK (starting_capital_cents >= 0),

    current_capital_cents INTEGER NOT NULL
        CHECK (current_capital_cents >= 0),

    created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,

    FOREIGN KEY (owner_user_id)
        REFERENCES users(id)
        ON DELETE CASCADE,

    UNIQUE (owner_user_id, name)
);

-- PRODUCTS
CREATE TABLE IF NOT EXISTS products (
    id INTEGER PRIMARY KEY AUTOINCREMENT,

    business_id INTEGER NOT NULL,

    name TEXT NOT NULL,

    cost_price_cents INTEGER NOT NULL
        CHECK (cost_price_cents >= 0),

    selling_price_cents INTEGER NOT NULL
        CHECK (selling_price_cents > 0),

    stock_quantity INTEGER NOT NULL DEFAULT 0
        CHECK (stock_quantity >= 0),

    created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,

    FOREIGN KEY (business_id)
        REFERENCES businesses(id)
        ON DELETE CASCADE,

    UNIQUE (business_id, name)
);

-- DATABASE VERSION
PRAGMA user_version = 1;
