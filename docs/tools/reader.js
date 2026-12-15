"use strict";
(() => {
  const byId = id => document.getElementById(id);
  const select = (s, base = document) => Array.from(base.querySelectorAll(s));
  const small = matchMedia("(max-width:1120px)");
  const menu = byId("menu");
  const find = byId("find");
  const sidebar = byId("sidebar");
  const zoom = byId("zoom");
  const links = select("nav a").map(a => {
    const sheet = byId(a.hash.slice(1));
    return {a, sheet, content: sheet.textContent.toLocaleLowerCase()};
  });
  function expand(value) {
    const open = value && small.matches;
    document.body.classList.toggle("open", open);
    menu.setAttribute("aria-expanded", String(open));
    document.querySelector("main").inert = open;
  }
  menu.onclick = () => expand(!document.body.classList.contains("open"));
  document.querySelector(".veil").onclick = () => expand(false);
  small.addEventListener("change", () => expand(false));
  select("a").forEach(a => {
    if (a.getAttribute("href").startsWith("#")) a.addEventListener("click", () => expand(false));
    else if (a.protocol === "https:") {
      a.target = "_blank";
      a.rel = "noreferrer noopener";
    }
  });

  let last = null;
  function position() {
    const current = links.filter(e => e.sheet.getBoundingClientRect().top <= innerHeight * .36).pop();
    if (last === current) return;
    last = current;
    links.forEach(({a}) => a.removeAttribute("aria-current"));
    if (current) {
      current.a.setAttribute("aria-current", "location");
      if (small.matches || find.value || sidebar.matches(":hover, :focus-within")) return;
      const rect = current.a.getBoundingClientRect();
      if (rect.top < 175 || rect.bottom > innerHeight - 16)
        sidebar.scrollTop += rect.top - innerHeight * .45;
    }
  }
  window.addEventListener("scroll", position, {passive:true});
  position();

  function search() {
    const query = find.value.trim().toLocaleLowerCase();
    const terms = query.split(/\s+/).filter(Boolean);
    const hits = [];
    for (const item of links) {
      item.a.hidden = !terms.every(t => item.content.includes(t));
      if (!item.a.hidden) hits.push(item);
    }
    select("nav .group").forEach(g => { g.hidden = g.querySelector("a:not([hidden])") === null; });
    byId("count").textContent = query ? hits.length + " ページが一致" : "全 " + hits.length + " 項目";
    sidebar.scrollTop = 0;
    if (!CSS.highlights) return;
    CSS.highlights.delete("results");
    if (!query) return;
    const ranges = [];
    for (const {sheet} of hits) {
      const walker = document.createTreeWalker(sheet.querySelector("article"), NodeFilter.SHOW_TEXT);
      let text;
      while ((text = walker.nextNode())) {
        const value = text.data.toLocaleLowerCase();
        for (const word of terms) {
          let index = 0;
          while ((index = value.indexOf(word,index)) !== -1 && ranges.length < 1800) {
            const range = new Range();
            range.setStart(text, index);
            index += word.length;
            range.setEnd(text, index);
            ranges.push(range);
          }
        }
      }
    }
    CSS.highlights.set("results", new Highlight(...ranges));
  }
  find.addEventListener("input",search);
  find.addEventListener("keydown",event => {
    if (event.isComposing) return;
    const a = sidebar.querySelector("nav a:not([hidden])");
    if (event.key === "Enter" && a) { a.click(); find.blur(); }
    if (event.key === "ArrowDown" && a) { event.preventDefault(); a.focus(); }
  });
  document.addEventListener("keydown", event => {
    if (event.isComposing || zoom.open) return;
    if (event.key === "Escape") {
      if (find.value) { find.value = ""; search(); }
      else { expand(false); find.blur(); }
    }
    if (event.key === "/" && document.activeElement !== find &&
        !event.ctrlKey && !event.metaKey && !event.altKey) {
      event.preventDefault();
      expand(true);
      find.focus();
      find.select();
    }
  });
  search();

  // Figures remain ordinary images when printing or reading without JavaScript.
  select("article figure img").forEach(img => {
    img.tabIndex = 0;
    img.setAttribute("role", "button");
    img.title = "図を拡大";
    img.onclick = () => {
      const copy = zoom.querySelector("img");
      copy.src = img.src;
      copy.alt = img.alt;
      zoom.classList.remove("big");
      byId("enlarge").textContent = "さらに拡大";
      zoom.showModal();
      zoom.querySelector("figure").scrollTo(0,0);
    };
    img.onkeydown = e => {
      if (e.key === " " || e.key === "Enter") { e.preventDefault(); img.click(); }
    };
  });
  byId("close").onclick = () => zoom.close();
  byId("enlarge").onclick = () => {
    byId("enlarge").textContent = zoom.classList.toggle("big") ? "全体を表示" : "さらに拡大";
  };
  zoom.addEventListener("click", e => { if (e.target === zoom) zoom.close(); });

  const watcher = new ResizeObserver(items => {
    for (const {target} of items) {
      const clipped = target.scrollWidth > target.clientWidth + 2;
      target.nextElementSibling.hidden = !clipped;
      if (clipped) target.tabIndex = 0;
      else target.removeAttribute("tabindex");
    }
  });
  select(".table").forEach(el => {
    const hint = document.createElement("p");
    hint.className = "pan screen";
    hint.textContent = "表は左右にスクロールできます　↔";
    el.after(hint);
    watcher.observe(el);
  });
})();
