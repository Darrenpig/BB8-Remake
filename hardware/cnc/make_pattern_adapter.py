"""图案转接盘出图脚本：改顶部 P 里的参数后直接运行，重出 PDF/PNG/DXF。

    python make_pattern_adapter.py

输出到本脚本所在目录。尺寸单位 mm。
"""
import math
import os
import numpy as np
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt

plt.rcParams['font.sans-serif'] = ['Microsoft YaHei', 'SimHei', 'DejaVu Sans']
plt.rcParams['axes.unicode_minus'] = False
from matplotlib.patches import Circle, Polygon
import ezdxf

# ---------------------------------------------------------------- 参数
P = dict(
    n=8,                 # 外圈孔数 / 凸瓣数
    base_r=30.0,         # 基圆半径
    lobe_cr=25.0,        # 凸瓣圆心所在半径
    lobe_r=9.0,          # 凸瓣半径
    hole_bcd=50.0,       # 8 个外圈孔的分布圆直径   <-- 与带轮过孔一致
    tap_d=2.85,          # #6-32 / M3.5 底孔
    clear_d=3.9,         # #6 过孔
    hub_bcd=24.0,        # 轮毂 4 孔分布圆直径      <-- 按实购轮毂
    hub_d=3.4,           # 轮毂孔
    hub_cb_d=6.0,        # 轮毂孔沉孔
    hub_cb_depth=3.0,
    bore=14.0,           # 中心孔（让 12 mm 轴 + 轮毂凸台）
    thick=5.0,
)

HERE = os.path.dirname(os.path.abspath(__file__))


def outline(theta, p):
    """基圆与 8 个凸瓣的并集边界（极坐标）。"""
    u = np.stack([np.cos(theta), np.sin(theta)])
    r = np.full(theta.shape, p['base_r'])
    for k in range(p['n']):
        a = 2 * math.pi * k / p['n']
        C = np.array([p['lobe_cr'] * math.cos(a), p['lobe_cr'] * math.sin(a)])
        cu = C @ u
        disc = cu ** 2 - (C @ C) + p['lobe_r'] ** 2
        t = np.where(disc > 0, cu + np.sqrt(np.maximum(disc, 0)), 0)
        r = np.maximum(r, t)
    return r


def pts_of(bcd, n, phase=0.0):
    return [(bcd / 2 * math.cos(phase + 2 * math.pi * k / n),
             bcd / 2 * math.sin(phase + 2 * math.pi * k / n)) for k in range(n)]


def write_dxf(path, p):
    doc = ezdxf.new('R2010', setup=True)
    doc.header['$INSUNITS'] = 4
    msp = doc.modelspace()
    for name, color in (('OUTLINE', 7), ('CLEAR', 3), ('TAP', 1), ('REF', 8)):
        doc.layers.add(name, color=color)

    th = np.linspace(0, 2 * math.pi, 1441)
    r = outline(th, p)
    msp.add_lwpolyline(list(zip(r * np.cos(th), r * np.sin(th))), close=True,
                       dxfattribs={'layer': 'OUTLINE'})
    msp.add_circle((0, 0), p['bore'] / 2, dxfattribs={'layer': 'OUTLINE'})

    for k, (x, y) in enumerate(pts_of(p['hole_bcd'], p['n'])):
        tapped = k % 2 == 1
        msp.add_circle((x, y), (p['tap_d'] if tapped else p['clear_d']) / 2,
                       dxfattribs={'layer': 'TAP' if tapped else 'CLEAR'})
    for x, y in pts_of(p['hub_bcd'], 4, math.pi / 4):
        msp.add_circle((x, y), p['hub_d'] / 2, dxfattribs={'layer': 'CLEAR'})
        msp.add_circle((x, y), p['hub_cb_d'] / 2, dxfattribs={'layer': 'REF'})
    doc.saveas(path)


def write_sheet(path, p):
    fig = plt.figure(figsize=(11.69, 8.27))
    ax = fig.add_axes([0.03, 0.20, 0.50, 0.72])
    ax.set_aspect('equal')
    ax.axis('off')

    th = np.linspace(0, 2 * math.pi, 1441)
    r = outline(th, p)
    ax.add_patch(Polygon(np.c_[r * np.cos(th), r * np.sin(th)], closed=True,
                         fill=False, lw=2.0, ec='k'))
    ax.add_patch(Circle((0, 0), p['bore'] / 2, fill=False, lw=2.0, ec='k'))

    for k, (x, y) in enumerate(pts_of(p['hole_bcd'], p['n'])):
        tapped = k % 2 == 1
        d = p['tap_d'] if tapped else p['clear_d']
        ax.add_patch(Circle((x, y), d / 2, fill=False, lw=1.5,
                            ec='#b02418' if tapped else '#0b5fa5'))
        if tapped:
            ax.add_patch(Circle((x, y), d / 2 * 0.72, fill=False, lw=.6,
                                ls=(0, (2, 1.6)), ec='#b02418'))
    for x, y in pts_of(p['hub_bcd'], 4, math.pi / 4):
        ax.add_patch(Circle((x, y), p['hub_d'] / 2, fill=False, lw=1.3, ec='#0b5fa5'))
        ax.add_patch(Circle((x, y), p['hub_cb_d'] / 2, fill=False, lw=.8, ls='--', ec='#777'))

    R = p['base_r'] + p['lobe_r'] + 2
    for ang in (0, 90, 45, 135):
        a = math.radians(ang)
        ax.plot([-R * math.cos(a), R * math.cos(a)], [-R * math.sin(a), R * math.sin(a)],
                '-.', lw=.45, color='#999', zorder=0)

    def arrowseg(p1, p2, text, toff=(0, 0), fs=9):
        ax.annotate('', xy=p1, xytext=p2,
                    arrowprops=dict(arrowstyle='<|-|>', lw=.7, color='#222',
                                    shrinkA=0, shrinkB=0, mutation_scale=8))
        ax.text((p1[0] + p2[0]) / 2 + toff[0], (p1[1] + p2[1]) / 2 + toff[1],
                text, ha='center', va='center', fontsize=fs,
                bbox=dict(fc='white', ec='none', pad=0.8))

    yb = -R - 6
    arrowseg((-p['hole_bcd'] / 2, yb), (p['hole_bcd'] / 2, yb),
             f"Ø{p['hole_bcd']:g} (8-Ø{p['clear_d']:g}/Ø{p['tap_d']:g})", (0, -1.5))
    for x in (-p['hole_bcd'] / 2, p['hole_bcd'] / 2):
        ax.plot([x, x], [yb - 0.5, yb + 3], '-', lw=.4, color='#666')

    yt = R + 5
    arrowseg((-p['hub_bcd'] / 2, yt), (p['hub_bcd'] / 2, yt),
             f"Ø{p['hub_bcd']:g} (4-Ø{p['hub_d']:g})", (0, 1.2))

    arrowseg((-p['bore'] / 2, 0), (p['bore'] / 2, 0), f"Ø{p['bore']:g}", (0, -1.6))
    arrowseg((-p['base_r'], -p['base_r'] - 2.0), (p['base_r'], -p['base_r'] - 2.0),
             "Ø66 外形", (0, -1.5))

    ax.set_xlim(-R - 8, R + 8)
    ax.set_ylim(-R - 10, R + 12)
    ax.text(-R - 5.5, 0, "A", fontsize=11, ha='center', va='center')
    ax.text(R + 5.5, 0, "A", fontsize=11, ha='center', va='center')
    ax.annotate('', xy=(-R - 4, 0), xytext=(R + 4, 0),
                arrowprops=dict(arrowstyle='-', lw=.5, color='#999', ls='--'), zorder=0)

    sec = fig.add_axes([0.055, 0.055, 0.44, 0.115])
    sec.set_aspect('equal')
    sec.axis('off')
    w, t = p['base_r'], p['thick']
    sec.plot([-w, w, w, -w, -w], [0, 0, -t, -t, 0], 'k-', lw=1.4)
    for s in (-p['bore'] / 2, p['bore'] / 2):
        sec.plot([s, s], [0, -t], 'k-', lw=1.4)
    for sgn in (-1, 1):
        x0 = sgn * p['hole_bcd'] / 2
        for s in (x0 - p['clear_d'] / 2, x0 + p['clear_d'] / 2):
            sec.plot([s, s], [0, -t], 'k-', lw=1.0)
    xs = p['hub_bcd'] / 2 * math.cos(math.pi / 4)
    for s in (-xs, xs):
        for e in (s - p['hub_d'] / 2, s + p['hub_d'] / 2):
            sec.plot([e, e], [0, -t], 'k-', lw=1.0)
        for e in (s - p['hub_cb_d'] / 2, s + p['hub_cb_d'] / 2):
            sec.plot([e, e], [-t, -t + p['hub_cb_depth']], 'k--', lw=.8)
    sec.annotate('', xy=(-w - 2, 0), xytext=(-w - 2, -t),
                 arrowprops=dict(arrowstyle='<|-|>', lw=.7, mutation_scale=8))
    sec.text(-w - 3.4, -t / 2, f"{t:g}", fontsize=8, va='center', ha='right')
    sec.set_xlim(-w - 7, w + 3)
    sec.set_ylim(-t - 4, 5)
    sec.text(-w - 6, 2.2, "A–A", fontsize=9)

    ax2 = fig.add_axes([0.545, 0.20, 0.44, 0.72])
    ax2.axis('off')
    txt = (
        "图案转接盘  PATTERN ADAPTER\n"
        "\n"
        "数量   2 件（两片同向，见注 1）\n"
        "材料   6061-T6\n"
        f"厚度   {p['thick']:g} mm\n"
        "表面   阳极氧化本色\n"
        "\n"
        "孔位规则（来自 Joe's Drive 原装配说明）\n"
        f"1  外圈 8 孔，45° 均布，位于 8 个凸瓣中心\n"
        f"   4× Ø{p['clear_d']:g} 过孔（蓝）\n"
        f"   4× Ø{p['tap_d']:g} 攻 #6-32（红），与过孔相隔 45°\n"
        f"2  轮毂孔 4× Ø{p['hub_d']:g}，Ø{p['hub_bcd']:g} 分布，\n"
        f"   背面 Ø{p['hub_cb_d']:g} 沉孔深 {p['hub_cb_depth']:g}\n"
        f"3  中心孔 Ø{p['bore']:g}\n"
        "\n"
        "注\n"
        "1  两片螺纹孔必须同相位：A 片的过孔正对 B 片的螺纹孔，\n"
        "   8 颗 #6×1/2\" 从两侧交替穿入带轮并拧入对侧。\n"
        "   两片反向装 = 装不上。\n"
        f"2  Ø{p['hole_bcd']:g} 必须与带轮上 8 个过孔的分布圆一致；\n"
        f"   Ø{p['hub_bcd']:g} 与 #6 螺纹规格按实购 12 mm 夹紧轮毂定，\n"
        "   下单前用实物复核，图纸这两个数可整体改。\n"
        "3  螺纹孔口倒角 0.3，全部去毛刺；平面度 0.05，\n"
        "   两面平行度 0.05。\n"
        "4  外圈 8 个螺纹孔只攻 4 个，另 4 个保持通孔，不可攻错。\n"
    )
    ax2.text(0, 1, txt, va='top', fontsize=9.2, linespacing=1.75)

    fig.text(0.5, 0.012,
             "ReMake BB-8 · 飞轮驱动组件 · 图案转接盘 · 单位 mm · A4 1:1 · 2026-12",
             ha='center', fontsize=8.5, color='#444')
    fig.savefig(path, dpi=220)


if __name__ == '__main__':
    write_dxf(os.path.join(HERE, "图案转接盘_pattern-adapter.dxf"), P)
    write_sheet(os.path.join(HERE, "图案转接盘_加工图.pdf"), P)
    write_sheet(os.path.join(HERE, "图案转接盘_加工图.png"), P)
    print("done")