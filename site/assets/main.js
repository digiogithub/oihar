// Motion for the Oihar page. Everything stays readable without it.
const $ = (s, r = document) => r.querySelector(s);
const $$ = (s, r = document) => [...r.querySelectorAll(s)];

// Menu
const nav = $(".nav"), toggle = $(".toggle");
const setMenu = (open) => {
  nav.classList.toggle("open", open);
  toggle.setAttribute("aria-expanded", open);
  document.body.style.overflow = open ? "hidden" : "";
};
toggle.addEventListener("click", () => setMenu(!nav.classList.contains("open")));
$$("#menu a").forEach((a) => a.addEventListener("click", () => setMenu(false)));
addEventListener("keydown", (e) => {
  if (e.key === "Escape" && nav.classList.contains("open")) { setMenu(false); toggle.focus(); }
});
matchMedia("(min-width:701px)").addEventListener("change", () => setMenu(false));

// The call: rings and a word that reach each ridge later and fainter
const hero = $(".hero"), land = $(".hero .land"), call = $(".call");
const greetings = ["Hello", "Hola"];
let turn = 0, quiet;
function callOut() {
  const word = greetings[turn++ % greetings.length];
  $$(".word", land).forEach((w) => { w.textContent = word; w.setAttribute("lang", word === "Hola" ? "es" : "en"); });
  land.classList.remove("calling");
  land.getBoundingClientRect(); // restart the animation
  land.classList.add("calling");
  clearTimeout(quiet);
  quiet = setTimeout(() => land.classList.remove("calling"), 4800);
}
call.addEventListener("click", callOut);
setTimeout(callOut, 900);

// The button follows the creature, whatever the scene is cropped to
new ResizeObserver(() => {
  const c = $(".hero-oihar .stem").getBoundingClientRect(), h = hero.getBoundingClientRect();
  Object.assign(call.style, { left: `${c.left - h.left}px`, top: `${c.top - h.top}px`, width: `${c.width}px`, height: `${c.height}px` });
}).observe(hero);

// Its eye follows the pointer
let pending;
if (!matchMedia("(prefers-reduced-motion:reduce)").matches) {
  addEventListener("pointermove", (e) => {
    if (pending) return;
    pending = requestAnimationFrame(() => {
      pending = 0;
      $$(".hero-oihar, .stage, .mate").forEach((el) => {
        const b = ($(".white", el) || el).getBoundingClientRect();
        if (b.bottom < 0 || b.top > innerHeight) return;
        const dx = e.clientX - b.left - b.width / 2, dy = e.clientY - b.top - b.height / 2;
        const d = Math.hypot(dx, dy) || 1, reach = Math.min(6, d / 24);
        el.style.setProperty("--ex", `${(dx / d) * reach}px`);
        el.style.setProperty("--ey", `${(dy / d) * reach}px`);
      });
    });
  }, { passive: true });
}

// Reveals, once each
const seen = new IntersectionObserver((list) => list.forEach((e) => {
  if (e.isIntersecting) { e.target.classList.add("in"); seen.unobserve(e.target); }
}), { rootMargin: "0px 0px -10% 0px" });
$$(".reveal").forEach((el) => seen.observe(el));

// Tagline, word by word as each one crosses the trigger line
const say = $(".say");
say.innerHTML = say.textContent.split(" ").map((w) => `<span>${w}</span>`).join(" ");
const words = new IntersectionObserver((list) => {
  list.filter((e) => e.isIntersecting).forEach((e, k) => {
    setTimeout(() => e.target.classList.add("on"), k * 90);
    words.unobserve(e.target);
  });
}, { rootMargin: "0px 0px -32% 0px" });
$$("span", say).forEach((w) => words.observe(w));

// A small companion once the hero is out of sight, with one remark for each section
const mate = document.createElement("a");
mate.className = "mate";
mate.href = "#top";
mate.setAttribute("aria-label", "Back to top");
mate.innerHTML = '<b aria-hidden="true"></b>';
mate.append($(".brand .oihar").cloneNode(true));
document.body.append(mate);
const remarks = { screens: "This is me, one day", today: "This part is real", look: "Go on, change me", questions: "Good question" };
let hush;
const sections = new IntersectionObserver((list) => list.forEach((e) => {
  const id = e.target.id;
  const link = $(`#menu a[href="#${id}"]`);
  if (link) e.isIntersecting ? link.setAttribute("aria-current", "true") : link.removeAttribute("aria-current");
  if (!e.isIntersecting || !remarks[id]) return;
  $("b", mate).textContent = remarks[id];
  delete remarks[id];
  mate.classList.add("says");
  clearTimeout(hush);
  hush = setTimeout(() => mate.classList.remove("says"), 3600);
}), { rootMargin: "-50% 0px -50% 0px" });
$$("section[id]").forEach((s) => sections.observe(s));
new IntersectionObserver(([e]) => {
  mate.classList.toggle("here", !e.isIntersecting);
  land.classList.toggle("resting", !e.isIntersecting);
}).observe(hero);

// Appearance picker: the choice also reaches the rest of the page
const pick = $(".pick"), stage = $(".stage");
pick.addEventListener("input", () => {
  const v = new FormData(pick);
  stage.dataset.form = v.get("form");
  stage.style.setProperty("--s", v.get("size") / 100);
  document.documentElement.style.setProperty("--oi", v.get("colour"));
  $(".oihar", mate).replaceWith($(`.stage .oihar:nth-child(${["frond", "seed", "leaf", "stone"].indexOf(v.get("form")) + 1})`).cloneNode(true));
});
pick.addEventListener("submit", (e) => e.preventDefault());
