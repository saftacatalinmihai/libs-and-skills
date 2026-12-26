// Finds the boxes in an area without looking at all of them. Each box sits in one cell of a
// grid whose cells are at least as large as the box, with one grid per power of two. A query
// then only has to look one cell further left and up than the area itself.

const SMALLEST = 256;
const keyOf = (cx, cy) => (cx + 0x100000) * 0x200000 + (cy + 0x100000);

export function createBoxes() {
  const levels = new Map(); // cell size -> Map of cell key -> items
  return {
    // Items keep their own box as x0, y0, x1, y1.
    add(item, x0, y0, x1, y1) {
      item.x0 = x0; item.y0 = y0; item.x1 = x1; item.y1 = y1;
      let size = SMALLEST;
      while (size < x1 - x0 || size < y1 - y0) size *= 2;
      let cells = levels.get(size);
      if (!cells) levels.set(size, (cells = new Map()));
      const key = keyOf(Math.floor(x0 / size), Math.floor(y0 / size)), cell = cells.get(key);
      if (cell) cell.push(item); else cells.set(key, [item]);
      item.cellSize = size;
      item.cellKey = key;
    },
    remove(item) {
      const cells = levels.get(item.cellSize), cell = cells.get(item.cellKey);
      if (cell.length === 1) cells.delete(item.cellKey);
      else { cell[cell.indexOf(item)] = cell.at(-1); cell.pop(); }
    },
    // Calls visit(item) for every box that touches the area. visit may return true to stop.
    each(x0, y0, x1, y1, visit) {
      const look = (cell) => {
        for (const item of cell) if (item.x0 <= x1 && item.x1 >= x0 && item.y0 <= y1 && item.y1 >= y0 && visit(item) === true) return true;
        return false;
      };
      for (const [size, cells] of levels) {
        const cx0 = Math.floor(x0 / size) - 1, cx1 = Math.floor(x1 / size), cy0 = Math.floor(y0 / size) - 1, cy1 = Math.floor(y1 / size);
        if ((cx1 - cx0 + 1) * (cy1 - cy0 + 1) > cells.size) { for (const cell of cells.values()) if (look(cell)) return; continue; }
        for (let cx = cx0; cx <= cx1; cx++) for (let cy = cy0; cy <= cy1; cy++) {
          const cell = cells.get(keyOf(cx, cy));
          if (cell && look(cell)) return;
        }
      }
    },
  };
}
