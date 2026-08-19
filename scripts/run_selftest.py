#!/usr/bin/env python3
"""
run_selftest.py — 解析设备 selftest 输出并给出 PASS/FAIL 结论

支持两种输入：
  1. --log <file>          : 解析已保存的串口日志
  2. --port <COM> [--baud]: 通过 pyserial 实时读取（可选依赖）

退出码：0 = 全部通过；1 = 有失败；2 = 未找到 selftest 结果
"""
import argparse
import re
import sys

SELFTEST_LINE = re.compile(r"\[SELFTEST\]\s+([\w_]+):\s+(PASS|FAIL)(?:\s*\((.+)\))?")


def parse(text: str):
    results = []
    for m in SELFTEST_LINE.finditer(text):
        results.append(m.groups())
    return results


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--log", default=None, help="串口日志文件")
    ap.add_argument("--port", default=None, help="串口设备，如 COM5 或 /dev/ttyUSB0")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--timeout", type=float, default=10.0, help="--port 模式下读取时长（秒）")
    args = ap.parse_args()

    text = ""
    if args.log:
        with open(args.log, "r", encoding="utf-8", errors="replace") as f:
            text = f.read()
    elif args.port:
        try:
            import serial
        except ImportError:
            print("需先安装 pyserial: pip install pyserial")
            return 2
        with serial.Serial(args.port, args.baud, timeout=1) as ser:
            # 读取若干秒，收集 selftest 输出
            import time
            deadline = time.time() + args.timeout
            buf = []
            while time.time() < deadline:
                line = ser.readline().decode("utf-8", errors="replace")
                if line:
                    buf.append(line)
            text = "".join(buf)
    else:
        ap.print_help()
        return 2

    results = parse(text)
    if not results:
        print("未找到 [SELFTEST] 结果。请先烧录并在设备上执行 'selftest' 命令。")
        return 2

    failed = [r for r in results if r[1] != "PASS"]
    for name, status, detail in results:
        print(f"  {name:24s} {status}" + (f"  ({detail})" if detail else ""))

    print(f"\n总计: {len(results) - len(failed)}/{len(results)} 通过")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
