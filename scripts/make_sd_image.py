#!/usr/bin/env python3
"""
make_sd_image.py — 生成用于测试的 FAT32 SD 卡镜像 / 预置目录

用途：
  1. 制作含预置 .gb/.sav 测试文件的目录（--prepare-dir）
  2. 在 Linux/macOS 上制作可烧录的 FAT32 镜像（--make-image）
  3. 在 Windows 上打印操作指引（用资源管理器格式化 TF 卡后拷贝文件）

用法：
  python make_sd_image.py --prepare-dir scripts/sd_image --with-placeholders
  python make_sd_image.py --make-image out/sd.img
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

PLACEHOLDER_GB = b"GBTEST" + b"\x00" * 1024  # 1KB 占位（非合法 ROM，仅测试菜单/列表）


def prepare_dir(out_dir: str, placeholders: bool) -> None:
    os.makedirs(out_dir, exist_ok=True)
    if placeholders:
        for name in ["TETRIS.GBS", "MARIOLAN.GBS"]:
            path = os.path.join(out_dir, name)
            if not os.path.exists(path):
                with open(path, "wb") as f:
                    f.write(PLACEHOLDER_GB)
    readme = os.path.join(out_dir, "README.txt")
    with open(readme, "w", encoding="utf-8") as f:
        f.write("将你的合法 .gb ROM 拷贝到 TF 卡根目录（FAT32）。\n")
        f.write("子目录暂不支持。存档 .sav 由模拟器自动读写。\n")
    print(f"[ok] prepared dir: {out_dir}")


def make_image_linux(src_dir: str, img: str, size_mb: int = 8) -> int:
    if not shutil.which("mkfs.vfat"):
        print("需要安装 dosfstools (mkfs.vfat)")
        return 1
    with tempfile.TemporaryDirectory() as tmp:
        loop = os.path.join(tmp, "sd.img")
        rc = subprocess.run(["dd", "if=/dev/zero", f"of={loop}",
                             f"bs=1M", f"count={size_mb}"], check=False)
        if rc.returncode:
            return rc.returncode
        rc = subprocess.run(["mkfs.vfat", loop], check=False)
        if rc.returncode:
            return rc.returncode
        for fn in os.listdir(src_dir):
            subprocess.run(["mcopy", "-i", loop, os.path.join(src_dir, fn), "::/"],
                           check=False)
        os.makedirs(os.path.dirname(os.path.abspath(img)), exist_ok=True)
        shutil.copy(loop, img)
    print(f"[ok] image: {img} ({size_mb}MB FAT32)")
    return 0


def make_image_windows(src_dir: str) -> int:
    print("Windows 制作 FAT32 镜像：")
    print("  1. 插入 TF 卡，用资源管理器格式化为 FAT32")
    print(f"  2. 将 {src_dir} 内文件拷贝到 TF 卡根目录")
    print("  （本脚本暂不自动制作镜像；CI 可在 Linux runner 上执行）")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--prepare-dir", default="scripts/sd_image")
    ap.add_argument("--with-placeholders", action="store_true")
    ap.add_argument("--make-image", default=None)
    ap.add_argument("--size-mb", type=int, default=8)
    args = ap.parse_args()

    prepare_dir(args.prepare_dir, args.with_placeholders)

    if args.make_image:
        if sys.platform.startswith("linux"):
            return make_image_linux(args.prepare_dir, args.make_image, args.size_mb)
        if sys.platform == "darwin":
            print("macOS: 请用磁盘工具创建 FAT32 镜像，或手工格式化 TF 卡")
            return 0
        return make_image_windows(args.prepare_dir)
    return 0


if __name__ == "__main__":
    sys.exit(main())
