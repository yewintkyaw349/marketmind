const $ = (id) => document.getElementById(id);
let state = null;
// Formats an amount in the business's currency (falls back to "1,234.00 XYZ")
const money = (n) => {
  const code = (state && state.business && state.business.currency) || "THB";
  try { return Number(n).toLocaleString("en-US", {style:"currency", currency:code}); }
  catch (e) { return Number(n).toLocaleString("en-US", {minimumFractionDigits:2, maximumFractionDigits:2}) + " " + code; }
};
async function api(path, options={}) {
  const res = await fetch(path, {headers:{"Content-Type":"application/json"}, ...options});
  const data = await res.json().catch(()=>({error:"Invalid server response"}));
  if (!res.ok) throw new Error(data.error || data.message || "Request failed");
  return data;
}
function toast(message) {
  $("toast").textContent = message;
  $("toast").classList.add("show");
  setTimeout(()=>$("toast").classList.remove("show"), 2600);
}
function setGreeting() {
  const now = new Date(), h = now.getHours();
  $("greeting").textContent = h < 12 ? "Good morning" : h < 18 ? "Good afternoon" : "Good evening";
  $("today").textContent = now.toLocaleDateString("en-US", {weekday:"long"}).toUpperCase() + ", BUSINESS OVERVIEW";
}
setGreeting();
async function refresh() {
  try {
    state = await api("/api/state");
    render();
    document.querySelector(".live-dot").textContent = "● C backend connected";
  } catch (e) {
    document.querySelector(".live-dot").textContent = "● Backend unavailable";
    toast("Could not connect to the C backend.");
  }
}
function render() {
  const products = state.products || [];
  $("bizName").textContent = state.business.name;
  $("currencyIcon").textContent = state.business.currency || "THB";
  $("capital").textContent = money(state.business.capital);
  $("productCount").textContent = products.length;
  $("totalStock").textContent = state.totalStock;
  $("lowStock").textContent = state.lowStockCount;
  $("alertCount").textContent = state.lowStockCount;
  const q = $("search").value.toLowerCase();
  const shown = products.filter(p=>p.name.toLowerCase().includes(q) || String(p.id).includes(q));
  $("productRows").innerHTML = shown.map(p=>`
    <tr>
      <td>${escapeHtml(p.name)}</td><td>#${p.id}</td><td>${money(p.cost)}</td>
      <td>${money(p.price)}</td><td>${p.stock}</td>
      <td><span class="status ${p.status === "LOW" ? "low":"ok"}">${p.status === "LOW" ? "LOW STOCK":"HEALTHY"}</span></td>
      <td><div class="row-actions"><button class="mini-btn" data-edit="${p.id}">Edit</button><button class="mini-btn" data-delete="${p.id}">Delete</button></div></td>
    </tr>`).join("") || `<tr><td colspan="7">No matching products.</td></tr>`;
  $("showing").textContent = `Showing ${shown.length} of ${products.length} products`;
  const low = products.filter(p=>p.status==="LOW");
  $("alerts").innerHTML = low.length ? low.map(p=>`<div class="alert-item"><div><strong>${escapeHtml(p.name)}</strong><small>Restock recommended</small></div><span class="alert-stock">${p.stock} left</span></div>`).join("") : `<p class="muted">All products are above the low-stock threshold.</p>`;
  $("restockProduct").innerHTML = products.map(p=>`<option value="${p.id}">${escapeHtml(p.name)} · ${p.stock} in stock</option>`).join("");
}
function escapeHtml(s) { return String(s).replace(/[&<>"']/g, c=>({"&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;","'":"&#39;"}[c])); }
function openAdd() {
  $("productForm").reset(); $("editId").value=""; $("dialogTitle").textContent="Add product";
  $("stockLabel").style.display="block"; $("productStock").required=true;
  $("productDialog").showModal();
}
function openEdit(id) {
  const p=state.products.find(x=>x.id===id); if(!p)return;
  $("productForm").reset(); $("editId").value=id; $("dialogTitle").textContent="Edit product";
  $("productName").value=p.name; $("productCost").value=p.cost; $("productPrice").value=p.price;
  $("stockLabel").style.display="none"; $("productStock").required=false;
  $("productDialog").showModal();
}
$("addOpen").addEventListener("click",openAdd);
$("dialogClose").addEventListener("click",()=>$("productDialog").close());
$("cancelDialog").addEventListener("click",()=>$("productDialog").close());
$("search").addEventListener("input",render);
$("productRows").addEventListener("click",async e=>{
  const edit=e.target.dataset.edit, del=e.target.dataset.delete;
  if(edit) openEdit(Number(edit));
  if(del && confirm("Delete this product?")) {
    try { await api(`/api/products/${del}`,{method:"DELETE"}); await refresh(); toast("Product deleted."); }
    catch(err){toast(err.message);}
  }
});
$("productForm").addEventListener("submit",async e=>{
  e.preventDefault();
  const id=$("editId").value;
  const payload={name:$("productName").value.trim(),cost:Number($("productCost").value),price:Number($("productPrice").value),stock:Number($("productStock").value||0)};
  if(payload.name.includes(",")){toast("Product names cannot contain commas.");return;}
  try {
    if(id) await api(`/api/products/${id}`,{method:"PUT",body:JSON.stringify(payload)});
    else await api("/api/products",{method:"POST",body:JSON.stringify(payload)});
    $("productDialog").close(); await refresh(); toast(id?"Product updated.":"Product added.");
  } catch(err){toast(err.message);}
});
$("restockForm").addEventListener("submit",async e=>{
  e.preventDefault();
  const id=Number($("restockProduct").value), units=Number($("restockUnits").value);
  try {
    await api("/api/restock",{method:"POST",body:JSON.stringify({id,units})});
    $("restockUnits").value=""; await refresh(); toast(`Successfully restocked ${units} units.`);
  } catch(err){toast(err.message);}
});
refresh();
