// Aperçu 3D du cube dans un canvas 2D : 1000 voxels projetés en perspective, rotation à la souris / au doigt.
'use strict';
const Preview = (() => {
  let canvas, ctx, yaw = -0.6, pitch = 0.45, data = new Uint8Array(3000), drag = null;
  const pts = new Array(1000);

  function init(el) {
    canvas = el;
    ctx = canvas.getContext('2d');
    const down = (x, y) => { drag = {x, y, yaw, pitch}; };
    const move = (x, y) => {
      if (!drag) return;
      yaw = drag.yaw + (x - drag.x) * 0.01;
      pitch = Math.max(-1.4, Math.min(1.4, drag.pitch + (y - drag.y) * 0.01));
      draw();
    };
    canvas.addEventListener('mousedown', e => down(e.clientX, e.clientY));
    window.addEventListener('mousemove', e => move(e.clientX, e.clientY));
    window.addEventListener('mouseup', () => { drag = null; });
    canvas.addEventListener('touchstart', e => { const t = e.touches[0]; down(t.clientX, t.clientY); e.preventDefault(); }, {passive: false});
    canvas.addEventListener('touchmove', e => { const t = e.touches[0]; move(t.clientX, t.clientY); e.preventDefault(); }, {passive: false});
    canvas.addEventListener('touchend', () => { drag = null; });
    draw();
  }

  function update(buf) {
    data = buf;
    draw();
  }

  function draw() {
    if (!ctx) return;
    const w = canvas.width, h = canvas.height;
    ctx.clearRect(0, 0, w, h);
    const cy = Math.cos(yaw), sy = Math.sin(yaw), cp = Math.cos(pitch), sp = Math.sin(pitch);
    const scale = w / 14, dist = 26;
    for (let z = 0, i = 0; z < 10; z++) for (let y = 0; y < 10; y++) for (let x = 0; x < 10; x++, i++) {
      // repère cube (x droite, y arrière, z haut) → caméra
      const X = x - 4.5, Y = y - 4.5, Z = z - 4.5;
      const rx = X * cy - Y * sy, ry = X * sy + Y * cy;      // rotation autour de z
      const depth = ry * cp - Z * sp, up = ry * sp + Z * cp;  // inclinaison
      const k = dist / (dist + depth);
      pts[i] = {i, sx: w / 2 + rx * scale * k, sy: h / 2 - up * scale * k, k, depth};
    }
    pts.sort((a, b) => b.depth - a.depth);
    for (const p of pts) {
      const r = data[p.i * 3], g = data[p.i * 3 + 1], b = data[p.i * 3 + 2];
      const lit = r + g + b > 6;
      ctx.beginPath();
      ctx.arc(p.sx, p.sy, (lit ? 4.2 : 1.6) * p.k, 0, 6.2832);
      if (lit) {
        // renforce les faibles valeurs pour qu'elles restent visibles à l'écran
        const f = v => Math.round(255 * Math.pow(v / 255, 0.6));
        ctx.fillStyle = `rgb(${f(r)},${f(g)},${f(b)})`;
      } else {
        ctx.fillStyle = 'rgba(140,150,170,0.18)';
      }
      ctx.fill();
    }
  }

  return {init, update};
})();
