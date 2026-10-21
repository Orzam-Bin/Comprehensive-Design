"""BookShelf 格式的独立 Python 解析器。

这是**异源对照实现**：刻意不复用 C++ 侧的任何产物，独立地把
.nodes / .nets / .pl 读一遍，用来交叉验证 C++ 实现的结果。

如果两边都是同一份代码跑出来的，「一致」只能说明程序没崩，说明不了算对没算对；
两条独立路径给出同一个数，才是有效验证。

坐标约定（与 C++ 侧一致，见 myplace.h）：
    .pl 的 (x, y) 是单元左下角
    center = coor + (width/2, height/2)
    引脚绝对位置 = center + offset
"""

import os
import re


class Cell(object):
    """一个单元。terminal 属性由 .nodes 的行尾关键字决定。"""

    __slots__ = ("name", "width", "height", "is_terminal",
                 "x", "y", "is_fixed", "pins")

    def __init__(self, name, width, height, is_terminal):
        self.name = name
        self.width = width
        self.height = height
        self.is_terminal = is_terminal
        self.x = 0.0          # 左下角
        self.y = 0.0
        self.is_fixed = False
        self.pins = []        # [(net, offset_x, offset_y), ...]

    @property
    def center(self):
        return (self.x + self.width * 0.5, self.y + self.height * 0.5)


class Design(object):
    def __init__(self):
        self.cells = {}       # name -> Cell
        self.movable = []     # 可移动单元（含 .pl 里没标 FIXED 的）
        self.terminals = []
        self.nets = {}        # net name -> [Cell, ...]

    def read_nodes(self, path):
        with open(path) as f:
            for line in f:
                line = line.strip()
                if not line or line.startswith("#"):
                    continue
                if line.startswith("UCLA") or line.startswith("Num"):
                    continue
                parts = line.split()
                if len(parts) < 3:
                    continue
                name, w, h = parts[0], float(parts[1]), float(parts[2])
                # 行尾第 4 个 token 是 'terminal' 才是固定终端；
                # 不能按数量切——adaptec1 里终端恰好是最后 543 行，那是巧合
                is_term = len(parts) >= 4 and parts[3] == "terminal"
                cell = Cell(name, w, h, is_term)
                self.cells[name] = cell
                (self.terminals if is_term else self.movable).append(cell)

    def read_nets(self, path):
        net = None
        with open(path) as f:
            for line in f:
                line = line.rstrip()
                if not line.strip() or line.lstrip().startswith("#"):
                    continue
                if line.startswith("UCLA") or line.startswith("Num"):
                    continue
                if line.startswith("NetDegree"):
                    net = []
                    self.nets[line.split()[3]] = net
                    continue
                if net is None:
                    continue
                # 形如：\to197239\tI : -0.500000\t-6.000000
                m = re.match(r"\s*(\S+)\s+(\S)\s*:\s*(\S+)\s+(\S+)\s*$", line)
                if not m:
                    continue
                cell = self.cells.get(m.group(1))
                if cell is None:
                    continue
                net.append((cell, float(m.group(3)), float(m.group(4))))
                cell.pins.append((net, float(m.group(3)), float(m.group(4))))

    def read_pl(self, path):
        with open(path) as f:
            for line in f:
                line = line.strip()
                if not line or line.startswith("#"):
                    continue
                if line.startswith("UCLA"):
                    continue
                parts = line.split()
                if len(parts) < 4:
                    continue
                cell = self.cells.get(parts[0])
                if cell is None:
                    continue
                cell.x = float(parts[1])
                cell.y = float(parts[2])
                if "FIXED" in line:
                    cell.is_fixed = True

    def pin_abs(self, cell, ox, oy):
        cx, cy = cell.center
        return (cx + ox, cy + oy)


def load(data_dir, base):
    """读入一个数据集，返回 Design。base 是主文件名，如 'thin1'。"""
    d = Design()
    d.read_nodes(os.path.join(data_dir, base + ".nodes"))
    d.read_nets(os.path.join(data_dir, base + ".nets"))
    d.read_pl(os.path.join(data_dir, base + ".pl"))
    return d


def net_hpwl(design, pins):
    if len(pins) < 2:
        return 0.0
    xs = []
    ys = []
    for cell, ox, oy in pins:
        px, py = design.pin_abs(cell, ox, oy)
        xs.append(px)
        ys.append(py)
    return (max(xs) - min(xs)) + (max(ys) - min(ys))


def total_hpwl(design):
    return sum(net_hpwl(design, pins) for pins in design.nets.values())


if __name__ == "__main__":
    import sys
    if len(sys.argv) < 3:
        print("用法: python3 bookshelf.py <数据集目录> <主文件名>")
        sys.exit(2)
    d = load(sys.argv[1], sys.argv[2])
    print("可移动单元: %d   终端: %d   网络: %d"
          % (len(d.movable), len(d.terminals), len(d.nets)))
    print("总 HPWL: %.1f" % total_hpwl(d))
