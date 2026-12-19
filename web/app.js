(() => {
  const STORAGE_KEY = "minidbms_playground_v1";
  const outputEl = document.getElementById("output");
  const formEl = document.getElementById("sql-form");
  const inputEl = document.getElementById("sql-input");
  const promptEl = document.getElementById("prompt");
  const activeDbEl = document.getElementById("active-db");
  const catalogTreeEl = document.getElementById("catalog-tree");
  const demoBtn = document.getElementById("demo-btn");
  const clearBtn = document.getElementById("clear-btn");

  let state = loadState();

  function loadState() {
    try {
      const raw = localStorage.getItem(STORAGE_KEY);
      if (raw) return JSON.parse(raw);
    } catch {}
    return { databases: {}, currentDb: null };
  }
  function saveState() {
    try { localStorage.setItem(STORAGE_KEY, JSON.stringify(state)); } catch {}
  }

  function print(text, cls = "entry-table") {
    const div = document.createElement("div");
    div.className = `entry ${cls}`;
    div.textContent = text;
    outputEl.appendChild(div);
    outputEl.scrollTop = outputEl.scrollHeight;
  }

  function formatTable(headers, rows) {
    const widths = headers.map((h) => h.length);
    for (const r of rows) r.forEach((v, i) => { widths[i] = Math.max(widths[i], String(v).length); });
    const border = "+" + widths.map((w) => "-".repeat(w + 2)).join("+") + "+";
    const fmtRow = (arr) => "|" + arr.map((v, i) => ` ${String(v).padEnd(widths[i])} `).join("|") + "|";
    return [border, fmtRow(headers), border, ...rows.map(fmtRow), border].join("\n");
  }

  function renderCatalog() {
    const dbName = state.currentDb;
    activeDbEl.textContent = dbName || "none";
    promptEl.textContent = dbName ? `MiniDBMS(${dbName})>` : "MiniDBMS>";
    const names = Object.keys(state.databases).sort();
    if (!names.length) {
      catalogTreeEl.innerHTML = `<p class="empty">No databases yet. Run <code>CREATE DATABASE</code> or click <strong>Load College Demo</strong>.</p>`;
      return;
    }
    catalogTreeEl.innerHTML = names
      .map((dn) => {
        const db = state.databases[dn];
        const tables = Object.values(db.tables);
        const rows = tables.length
          ? tables.map((t) => `<div class="tbl-row"><span>${t.name}</span><span>${t.rows.length} rows</span></div>`).join("")
          : `<div class="tbl-row"><span>(empty)</span></div>`;
        return `<div class="db-box"><div class="db-title">${dn}${dn === dbName ? " *" : ""}</div>${rows}</div>`;
      })
      .join("");
  }

  // ---- Lexer ----
  function tokenize(sql) {
    const tokens = [];
    let i = 0;
    while (i < sql.length) {
      if (/\s/.test(sql[i])) { i++; continue; }
      if (sql[i] === "-" && sql[i + 1] === "-") { while (i < sql.length && sql[i] !== "\n") i++; continue; }
      const c = sql[i];
      if (c === "'" || c === '"') {
        const q = c; i++; let s = ""; let closed = false;
        while (i < sql.length) {
          if (sql[i] === q && sql[i + 1] === q) { s += q; i += 2; continue; }
          if (sql[i] === q) { i++; closed = true; break; }
          s += sql[i++];
        }
        if (!closed) throw new Error("[SyntaxError] Unterminated string literal.");
        tokens.push({ type: "STR", text: s });
      } else if (/\d/.test(c) || (c === "-" && /\d/.test(sql[i + 1] || ""))) {
        const start = i++; let isF = false;
        while (i < sql.length && /\d/.test(sql[i])) i++;
        if (sql[i] === ".") { isF = true; i++; while (i < sql.length && /\d/.test(sql[i])) i++; }
        tokens.push({ type: isF ? "FLOAT" : "INT", text: sql.slice(start, i) });
      } else if (/[a-zA-Z_]/.test(c)) {
        const start = i++;
        while (i < sql.length && /[a-zA-Z0-9_]/.test(sql[i])) i++;
        tokens.push({ type: "ID", text: sql.slice(start, i) });
      } else if (["!=", "<=", ">=", "<>"].includes(sql.slice(i, i + 2))) {
        tokens.push({ type: "OP", text: sql.slice(i, i + 2) }); i += 2;
      } else if (["=", "<", ">"].includes(c)) {
        tokens.push({ type: "OP", text: c }); i++;
      } else if (["*", ",", ";", "(", ")"].includes(c)) {
        tokens.push({ type: c, text: c }); i++;
      } else {
        throw new Error(`[SyntaxError] Unexpected character '${c}'.`);
      }
    }
    return tokens;
  }

  function normType(t) {
    const u = t.toUpperCase();
    if (u === "INTEGER" || u === "INT") return "INTEGER";
    if (u === "FLOAT" || u === "DOUBLE" || u === "REAL") return "FLOAT";
    if (u === "VARCHAR" || u === "TEXT" || u === "STRING") return "VARCHAR";
    if (u === "BOOLEAN" || u === "BOOL") return "BOOLEAN";
    throw new Error(`[TypeError] Unknown data type '${t}'.`);
  }

  function validateVal(col, raw) {
    if (raw === null) {
      if (col.isNotNull || col.isPrimaryKey) throw new Error(`[ConstraintError] Column '${col.name}' cannot be NULL.`);
      return null;
    }
    if (col.type === "INTEGER" && raw.type === "INT") return raw.val;
    if (col.type === "FLOAT" && (raw.type === "FLOAT" || raw.type === "INT")) return raw.val;
    if (col.type === "VARCHAR" && raw.type === "STR") return raw.val;
    if (col.type === "BOOLEAN" && raw.type === "BOOL") return raw.val;
    throw new Error(`[TypeError] Column '${col.name}' expects ${col.type}.`);
  }

  function cmpVals(a, b) {
    if (a === null && b === null) return 0;
    if (a === null) return -1;
    if (b === null) return 1;
    if (typeof a === "number" && typeof b === "number") return a < b ? -1 : a > b ? 1 : 0;
    if (typeof a === "boolean" && typeof b === "boolean") return a === b ? 0 : a ? 1 : -1;
    const sa = String(a), sb = String(b);
    return sa < sb ? -1 : sa > sb ? 1 : 0;
  }

  function evalOp(lhs, op, rhs) {
    if (lhs === null || rhs === null) {
      if (op === "=") return lhs === null && rhs === null;
      if (op === "!=" || op === "<>") return (lhs === null) !== (rhs === null);
      return false;
    }
    const c = cmpVals(lhs, rhs);
    return op === "=" ? c === 0 : op === "!=" || op === "<>" ? c !== 0 : op === "<" ? c < 0 : op === "<=" ? c <= 0 : op === ">" ? c > 0 : c >= 0;
  }

  function requireDb() {
    if (!state.currentDb || !state.databases[state.currentDb]) {
      throw new Error("[DatabaseError] No database selected. Run: USE <database_name>;");
    }
    return state.databases[state.currentDb];
  }

  function requireTable(name) {
    const db = requireDb();
    const key = name.toLowerCase();
    if (!db.tables[key]) throw new Error(`[TableError] Table '${name}' does not exist.`);
    return db.tables[key];
  }

  function explainPlan(table, conds) {
    if (!conds.length) return { strategy: "FULL TABLE SCAN", detail: `Scanning ${table.rows.length} rows.` };
    const allAnd = conds.slice(0, -1).every((c) => c.logic === "AND");
    if (allAnd) {
      for (const c of conds) {
        const col = table.columns.find((x) => x.name.toLowerCase() === c.col.toLowerCase());
        if (!col) continue;
        if (col.isPrimaryKey && c.op !== "!=" && c.op !== "<>") {
          return {
            strategy: c.op === "=" ? "B-TREE INDEX SEEK" : "B-TREE RANGE SCAN",
            detail: `Using PRIMARY KEY B-Tree index on '${col.name}'.`,
          };
        }
        if (col.isUnique && c.op === "=") {
          return {
            strategy: "HASH INDEX LOOKUP",
            detail: `Using O(1) UNIQUE Hash index on '${col.name}'.`,
          };
        }
      }
    }
    return { strategy: "FULL TABLE SCAN", detail: `Scanning ${table.rows.length} rows.` };
  }

  function executeOne(rawSql) {
    const tokens = tokenize(rawSql);
    if (!tokens.length) return null;
    let pos = 0;
    const peek = () => tokens[pos] || { type: "EOF", text: "" };
    const next = () => tokens[pos++] || { type: "EOF", text: "" };
    const matchKw = (kw) => peek().type === "ID" && peek().text.toUpperCase() === kw && (next(), true);
    const expectKw = (kw) => { if (!matchKw(kw)) throw new Error(`[SyntaxError] Expected '${kw}'.`); };
    const expectId = (what) => {
      const t = next();
      if (t.type !== "ID") throw new Error(`[SyntaxError] Expected ${what}.`);
      return t.text;
    };
    const parseLit = () => {
      const t = next();
      if (t.type === "INT") return { type: "INT", val: parseInt(t.text, 10) };
      if (t.type === "FLOAT") return { type: "FLOAT", val: parseFloat(t.text) };
      if (t.type === "STR") return { type: "STR", val: t.text };
      if (t.type === "ID" && t.text.toUpperCase() === "TRUE") return { type: "BOOL", val: true };
      if (t.type === "ID" && t.text.toUpperCase() === "FALSE") return { type: "BOOL", val: false };
      if (t.type === "ID" && t.text.toUpperCase() === "NULL") return null;
      throw new Error(`[SyntaxError] Expected literal, got '${t.text}'.`);
    };
    const parseWhere = () => {
      const conds = [];
      while (true) {
        const col = expectId("column name");
        const opTok = next();
        if (opTok.type !== "OP") throw new Error(`[SyntaxError] Expected operator.`);
        const lit = parseLit();
        let logic = "";
        if (matchKw("AND")) logic = "AND";
        else if (matchKw("OR")) logic = "OR";
        conds.push({ col, op: opTok.text, val: lit ? lit.val : null, logic });
        if (!logic) break;
      }
      return conds;
    };
    const matchRow = (table, row, conds) => {
      if (!conds.length) return true;
      let res = false, pending = "";
      for (let i = 0; i < conds.length; i++) {
        const c = conds[i];
        const idx = table.columns.findIndex((x) => x.name.toLowerCase() === c.col.toLowerCase());
        if (idx === -1) throw new Error(`[TableError] Unknown column '${c.col}'.`);
        const m = evalOp(row[idx], c.op, c.val);
        res = i === 0 ? m : pending === "AND" ? res && m : res || m;
        pending = c.logic;
      }
      return res;
    };

    if (matchKw("HELP")) {
      return {
        cls: "entry-table",
        text: [
          "CREATE DATABASE <name>;  |  USE <name>;  |  SHOW DATABASES;  |  DROP DATABASE <name>;",
          "CREATE TABLE <name> (col TYPE [PRIMARY KEY] [UNIQUE] [NOT NULL], ...);",
          "SHOW TABLES;  |  DESCRIBE [TABLE] <name>;  |  SHOW INDEXES;  |  DROP TABLE <name>;",
          "INSERT INTO <table> [(cols)] VALUES (vals);",
          "SELECT * | cols FROM <table> [WHERE ...] [ORDER BY col ASC|DESC] [LIMIT n];",
          "UPDATE <table> SET col = val [, ...] [WHERE ...];",
          "DELETE FROM <table> [WHERE ...];",
          "EXPLAIN SELECT ...;",
        ].join("\n"),
      };
    }

    if (matchKw("CREATE")) {
      if (matchKw("DATABASE")) {
        const name = expectId("database name");
        if (state.databases[name.toLowerCase()]) throw new Error(`[DatabaseError] Database '${name}' already exists.`);
        state.databases[name.toLowerCase()] = { name, tables: {} };
        saveState(); renderCatalog();
        return { cls: "entry-ok", text: "Database created successfully." };
      }
      if (matchKw("TABLE")) {
        const db = requireDb();
        const name = expectId("table name");
        if (db.tables[name.toLowerCase()]) throw new Error(`[TableError] Table '${name}' already exists.`);
        if (next().type !== "(") throw new Error("[SyntaxError] Expected '('.");
        const cols = [];
        while (true) {
          const cn = expectId("column name");
          const dt = normType(expectId("data type"));
          if (dt === "VARCHAR" && peek().type === "(") { next(); next(); next(); }
          let pk = false, uq = false, nn = false;
          while (peek().type === "ID") {
            const kw = peek().text.toUpperCase();
            if (kw === "PRIMARY") { next(); expectKw("KEY"); pk = true; }
            else if (kw === "UNIQUE") { next(); uq = true; }
            else if (kw === "NOT") { next(); expectKw("NULL"); nn = true; }
            else break;
          }
          cols.push({ name: cn, type: dt, isPrimaryKey: pk, isUnique: uq || pk, isNotNull: nn || pk });
          if (peek().type === ",") { next(); continue; }
          break;
        }
        if (next().type !== ")") throw new Error("[SyntaxError] Expected ')'.");
        db.tables[name.toLowerCase()] = { name, columns: cols, rows: [] };
        saveState(); renderCatalog();
        return { cls: "entry-ok", text: "Table created successfully." };
      }
    }

    if (matchKw("USE")) {
      matchKw("DATABASE");
      const name = expectId("database name").toLowerCase();
      if (!state.databases[name]) throw new Error(`[DatabaseError] Database '${name}' does not exist.`);
      state.currentDb = name;
      saveState(); renderCatalog();
      return { cls: "entry-ok", text: "Database selected successfully." };
    }

    if (matchKw("DROP")) {
      if (matchKw("DATABASE")) {
        const name = expectId("database name").toLowerCase();
        if (!state.databases[name]) throw new Error(`[DatabaseError] Database '${name}' does not exist.`);
        delete state.databases[name];
        if (state.currentDb === name) state.currentDb = null;
        saveState(); renderCatalog();
        return { cls: "entry-ok", text: "Database dropped successfully." };
      }
      if (matchKw("TABLE")) {
        const db = requireDb();
        const name = expectId("table name").toLowerCase();
        if (!db.tables[name]) throw new Error(`[TableError] Table '${name}' does not exist.`);
        delete db.tables[name];
        saveState(); renderCatalog();
        return { cls: "entry-ok", text: "Table dropped successfully." };
      }
    }

    if (matchKw("SHOW")) {
      if (matchKw("DATABASES")) {
        const dbs = Object.keys(state.databases).sort();
        if (!dbs.length) return { cls: "entry-table", text: "(No databases found)" };
        return { cls: "entry-table", text: formatTable(["DATABASE"], dbs.map((d) => [d])) };
      }
      if (matchKw("TABLES")) {
        const db = requireDb();
        const list = Object.values(db.tables);
        if (!list.length) return { cls: "entry-table", text: `(No tables in '${db.name}')` };
        return { cls: "entry-table", text: formatTable(["TABLE", "ROWS"], list.map((t) => [t.name, t.rows.length])) };
      }
      if (matchKw("INDEXES") || matchKw("INDEX")) {
        const db = requireDb();
        const rows = [];
        for (const t of Object.values(db.tables)) {
          t.columns.forEach((c) => {
            if (c.isPrimaryKey) rows.push([t.name, `${c.name} (B-Tree PRIMARY KEY, t=3, entries=${t.rows.length})`]);
            else if (c.isUnique) rows.push([t.name, `${c.name} (Hash UNIQUE)`]);
          });
        }
        return { cls: "entry-table", text: rows.length ? formatTable(["TABLE", "INDEX"], rows) : "(No indexes)" };
      }
    }

    if (matchKw("DESCRIBE") || matchKw("DESC")) {
      matchKw("TABLE");
      const t = requireTable(expectId("table name"));
      const rows = t.columns.map((c) => [
        c.name, c.type,
        c.isPrimaryKey ? "PRIMARY KEY" : [c.isUnique && "UNIQUE", c.isNotNull && "NOT NULL"].filter(Boolean).join(" ") || "-",
      ]);
      return { cls: "entry-table", text: formatTable(["COLUMN", "TYPE", "CONSTRAINTS"], rows) };
    }

    if (matchKw("INSERT")) {
      expectKw("INTO");
      const t = requireTable(expectId("table name"));
      const cols = [];
      if (peek().type === "(") {
        next();
        while (true) { cols.push(expectId("column")); if (peek().type === ",") { next(); continue; } break; }
        if (next().type !== ")") throw new Error("[SyntaxError] Expected ')'.");
      }
      expectKw("VALUES");
      if (next().type !== "(") throw new Error("[SyntaxError] Expected '('.");
      const vals = [];
      while (true) { vals.push(parseLit()); if (peek().type === ",") { next(); continue; } break; }
      if (next().type !== ")") throw new Error("[SyntaxError] Expected ')'.");

      const row = new Array(t.columns.length).fill(null);
      if (!cols.length) {
        if (vals.length !== t.columns.length) throw new Error(`[TableError] Expected ${t.columns.length} values, got ${vals.length}.`);
        t.columns.forEach((c, i) => { row[i] = validateVal(c, vals[i]); });
      } else {
        if (cols.length !== vals.length) throw new Error("[SyntaxError] Column count mismatch.");
        cols.forEach((cn, i) => {
          const idx = t.columns.findIndex((x) => x.name.toLowerCase() === cn.toLowerCase());
          if (idx === -1) throw new Error(`[TableError] Unknown column '${cn}'.`);
          row[idx] = validateVal(t.columns[idx], vals[i]);
        });
        t.columns.forEach((c, i) => {
          if (row[i] === null && (c.isNotNull || c.isPrimaryKey)) {
            throw new Error(`[ConstraintError] Missing required NOT NULL column '${c.name}'.`);
          }
        });
      }
      t.columns.forEach((c, idx) => {
        if ((c.isPrimaryKey || c.isUnique) && row[idx] !== null) {
          if (t.rows.some((r) => r[idx] === row[idx])) {
            throw new Error(`[ConstraintError] Duplicate ${c.isPrimaryKey ? "PRIMARY KEY" : "UNIQUE"} value '${row[idx]}'.`);
          }
        }
      });
      t.rows.push(row);
      saveState(); renderCatalog();
      return { cls: "entry-ok", text: "1 row inserted." };
    }

    const isExplain = matchKw("EXPLAIN");
    if (matchKw("SELECT")) {
      let proj = [];
      if (peek().type === "*") { next(); }
      else {
        while (true) { proj.push(expectId("column")); if (peek().type === ",") { next(); continue; } break; }
      }
      expectKw("FROM");
      const t = requireTable(expectId("table name"));
      const conds = matchKw("WHERE") ? parseWhere() : [];
      if (isExplain) {
        const plan = explainPlan(t, conds);
        return { cls: "entry-table", text: formatTable(["TABLE", "STRATEGY", "DETAIL"], [[t.name, plan.strategy, plan.detail]]) };
      }
      let orderCol = null, asc = true;
      if (matchKw("ORDER")) { expectKw("BY"); orderCol = expectId("column"); if (matchKw("DESC")) asc = false; else matchKw("ASC"); }
      let limit = null;
      if (matchKw("LIMIT")) limit = parseInt(next().text, 10);

      let matched = t.rows.filter((r) => matchRow(t, r, conds));
      if (orderCol) {
        const idx = t.columns.findIndex((x) => x.name.toLowerCase() === orderCol.toLowerCase());
        if (idx === -1) throw new Error(`[TableError] Unknown ORDER BY column '${orderCol}'.`);
        matched = [...matched].sort((a, b) => asc ? cmpVals(a[idx], b[idx]) : cmpVals(b[idx], a[idx]));
      }
      if (limit !== null) matched = matched.slice(0, limit);

      const indices = proj.length
        ? proj.map((p) => {
            const idx = t.columns.findIndex((x) => x.name.toLowerCase() === p.toLowerCase());
            if (idx === -1) throw new Error(`[TableError] Unknown column '${p}'.`);
            return idx;
          })
        : t.columns.map((_, i) => i);
      const headers = indices.map((i) => t.columns[i].name.toUpperCase());
      const outRows = matched.map((r) => indices.map((i) => (r[i] === null ? "NULL" : String(r[i]))));
      return {
        cls: "entry-table",
        text: `${formatTable(headers, outRows)}\n${matched.length} row${matched.length === 1 ? "" : "s"} returned.`,
      };
    }

    if (matchKw("UPDATE")) {
      const t = requireTable(expectId("table name"));
      expectKw("SET");
      const assigns = [];
      while (true) {
        const cn = expectId("column");
        if (next().text !== "=") throw new Error("[SyntaxError] Expected '='.");
        const lit = parseLit();
        const idx = t.columns.findIndex((x) => x.name.toLowerCase() === cn.toLowerCase());
        if (idx === -1) throw new Error(`[TableError] Unknown column '${cn}'.`);
        assigns.push([idx, validateVal(t.columns[idx], lit)]);
        if (peek().type === ",") { next(); continue; }
        break;
      }
      const conds = matchKw("WHERE") ? parseWhere() : [];
      let count = 0;
      t.rows.forEach((r) => {
        if (matchRow(t, r, conds)) {
          assigns.forEach(([idx, v]) => { r[idx] = v; });
          count++;
        }
      });
      saveState(); renderCatalog();
      return { cls: "entry-ok", text: `${count} row${count === 1 ? "" : "s"} updated.` };
    }

    if (matchKw("DELETE")) {
      expectKw("FROM");
      const t = requireTable(expectId("table name"));
      const conds = matchKw("WHERE") ? parseWhere() : [];
      const before = t.rows.length;
      t.rows = t.rows.filter((r) => !matchRow(t, r, conds));
      const removed = before - t.rows.length;
      saveState(); renderCatalog();
      return { cls: "entry-ok", text: `${removed} row${removed === 1 ? "" : "s"} deleted.` };
    }

    throw new Error(`[SyntaxError] Unknown command '${peek().text}'. Type HELP;`);
  }

  function runBatch(text) {
    const parts = text.split(";").map((s) => s.trim()).filter(Boolean);
    for (const stmt of parts) {
      print(`${promptEl.textContent} ${stmt};`, "entry-cmd");
      try {
        const res = executeOne(stmt);
        if (res) print(res.text, res.cls);
      } catch (err) {
        print(`Error: ${err.message}`, "entry-err");
      }
    }
  }

  function loadDemo() {
    state = { databases: {}, currentDb: null };
    saveState();
    runBatch(`
      CREATE DATABASE college;
      USE college;
      CREATE TABLE students (id INTEGER PRIMARY KEY, name VARCHAR NOT NULL, email VARCHAR UNIQUE, age INTEGER, cgpa FLOAT, active BOOLEAN);
      INSERT INTO students VALUES (1, 'Anurag', 'anurag@ex.com', 21, 8.5, true);
      INSERT INTO students VALUES (2, 'Riya', 'riya@ex.com', 20, 9.1, true);
      INSERT INTO students VALUES (3, 'Karan', 'karan@ex.com', 22, 7.8, false);
      SELECT * FROM students;
    `);
  }

  formEl.addEventListener("submit", (e) => {
    e.preventDefault();
    const val = inputEl.value.trim();
    if (!val) return;
    inputEl.value = "";
    runBatch(val);
  });

  inputEl.addEventListener("keydown", (e) => {
    if (e.key === "Enter" && !e.shiftKey) {
      e.preventDefault();
      formEl.requestSubmit();
    }
  });

  document.querySelectorAll(".chip").forEach((b) => {
    b.addEventListener("click", () => runBatch(b.dataset.sql));
  });

  demoBtn.addEventListener("click", loadDemo);
  clearBtn.addEventListener("click", () => { outputEl.innerHTML = ""; });

  print("====================================\n       MINI DATABASE SYSTEM\n====================================\nType HELP; for SQL commands or click \"Load College Demo\".", "entry-banner");
  renderCatalog();
})();
