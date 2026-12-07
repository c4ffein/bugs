/*
 * table-ink.js — the living ink of the bugs table (this repo's own; field-gpu.js and
 * field-chrome.js are the writings site's, unchanged).
 *
 * The strip engine redraws the text as a stencil, which is right for a few headings
 * and wrong for a table: thousands of cells to lay again after every filter, sort,
 * resize or sideways scroll. Here the browser keeps drawing the text, and the text is
 * used as the mask:
 *   - one canvas behind the table, as large as the part of it in the window (it is
 *     position: sticky), filled with the field by the same shader (field-gpu.js's
 *     WGSL, given a 1x1 opaque stencil so it paints everywhere);
 *   - the table over it, black on white with mix-blend-mode: screen (white on black
 *     with multiply in the dark theme): the page colour stays, and whatever the
 *     browser painted in the text colour shows the canvas instead.
 * So clipping, ellipses, scrolling and layout are the browser's, and nothing is ever
 * laid again. html.tb-ink is set while it runs; without it the table is plain text.
 */
(function () {
  "use strict";
  window.__tableInk = async function (box) {
    var core = window.__fieldGPUCore, root = document.documentElement;
    if (!core || !navigator.gpu || !box) return false;
    var canvas = null, dead = false;
    function stop() { dead = true; root.classList.remove("tb-ink"); if (canvas) canvas.remove(); }
    try {
      var adapter = await navigator.gpu.requestAdapter();
      if (!adapter) return false;
      var device = await adapter.requestDevice();
      var format = navigator.gpu.getPreferredCanvasFormat();
      var module = device.createShaderModule({ code: core.WGSL });
      var pipeline = device.createRenderPipeline({
        layout: "auto",
        vertex: { module: module, entryPoint: "vmain" },
        fragment: { module: module, entryPoint: "fmain", targets: [{ format: format }] },
        primitive: { topology: "triangle-list" },
      });
      // the shader multiplies the field by a stencil's alpha: an all-opaque one
      var tex = device.createTexture({ size: [1, 1], format: "rgba8unorm",
        usage: GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST });
      device.queue.writeTexture({ texture: tex }, new Uint8Array([255, 255, 255, 255]), { bytesPerRow: 4 }, [1, 1]);
      var ubuf = device.createBuffer({ size: 32, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });
      var bind = device.createBindGroup({ layout: pipeline.getBindGroupLayout(0), entries: [
        { binding: 0, resource: { buffer: ubuf } },
        { binding: 1, resource: tex.createView() },
        { binding: 2, resource: device.createSampler({ magFilter: "linear", minFilter: "linear" }) },
      ] });

      canvas = document.createElement("canvas");
      canvas.className = "tb-ink";
      canvas.setAttribute("aria-hidden", "true");
      box.prepend(canvas);
      var gctx = canvas.getContext("webgpu");
      if (!gctx) { stop(); return false; }
      gctx.configure({ device: device, format: format, alphaMode: "opaque" });

      // As large as the part of the table that can be in the window.
      var dpr = 1, table = box.lastElementChild;
      function size() {
        dpr = Math.min(window.devicePixelRatio || 1, 2);
        var w = Math.max(1, box.clientWidth), h = Math.max(1, Math.min(innerHeight, table.offsetHeight));
        canvas.style.height = h + "px";
        var cw = Math.floor(w * dpr), ch = Math.floor(h * dpr);
        if (canvas.width !== cw) canvas.width = cw;
        if (canvas.height !== ch) canvas.height = ch;
        once();
      }

      // The same clock as the strip engine's (it saves its phase in sessionStorage).
      var tBase = 0, t0 = null;
      try { tBase = parseFloat(sessionStorage.getItem("fc-clock")) || 0; } catch (_) {}
      if (!isFinite(tBase) || tBase < 0 || tBase > 1e5) tBase = 0;

      var reduced = matchMedia("(prefers-reduced-motion: reduce)").matches;
      var seen = true, raf = 0, first = true, uf = new Float32Array(8);
      function frame(now) {
        raf = 0;
        if (dead) return;
        if (seen) {
          if (t0 === null) t0 = now;
          var r = canvas.getBoundingClientRect();
          // where the canvas is in the document: the field is one, the nav's and the table's.
          // The table's own sideways scroll counts too, so the pattern travels with the
          // text left and right as it does up and down, instead of the text sliding under it.
          uf[0] = (r.left + window.scrollX + table.scrollLeft) * dpr; uf[1] = (r.top + window.scrollY) * dpr;
          uf[2] = canvas.width; uf[3] = canvas.height;
          uf[4] = tBase + ((now - t0) / 1000) * 4;
          uf[5] = root.getAttribute("data-theme") === "dark" ? 1 : 0;
          uf[6] = dpr;
          device.queue.writeBuffer(ubuf, 0, uf);
          var enc = device.createCommandEncoder();
          var pass = enc.beginRenderPass({ colorAttachments: [{ view: gctx.getCurrentTexture().createView(),
            clearValue: { r: 0, g: 0, b: 0, a: 1 }, loadOp: "clear", storeOp: "store" }] });
          pass.setPipeline(pipeline); pass.setBindGroup(0, bind); pass.draw(3); pass.end();
          device.queue.submit([enc.finish()]);
          if (first) { first = false; root.classList.add("tb-ink"); }
        }
        if (!reduced && seen) raf = requestAnimationFrame(frame);
      }
      function once() { if (!raf && !dead) raf = requestAnimationFrame(frame); }

      new IntersectionObserver(function (es) { seen = es[es.length - 1].isIntersecting; once(); }).observe(box);
      new ResizeObserver(size).observe(table);
      window.addEventListener("resize", size);
      window.addEventListener("scroll", once, { passive: true });
      table.addEventListener("scroll", once, { passive: true });
      new MutationObserver(once).observe(root, { attributes: true, attributeFilter: ["data-theme"] });
      device.lost.then(stop);
      size();
      return true;
    } catch (e) {
      stop();
      return false;
    }
  };
})();
