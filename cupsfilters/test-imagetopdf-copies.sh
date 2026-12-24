#!/usr/bin/env bash
#
# Regression test: when imagetopdf makes the copies itself, all of them must
# be there with "Collate=True" too, and every copy of a two-sided job must
# start on a new sheet.
#
# Like testfilters.sh, this runs from the top-level build directory.
#
set -euo pipefail

TESTFILTERS="./testfilters"
if [[ ! -x "${TESTFILTERS}" ]]; then
  echo "testfilters harness not found at ${TESTFILTERS}" >&2
  exit 99
fi

WORKDIR="$(mktemp -d ./imagetopdf-copies.XXXXXX)"
cleanup() { rm -rf "${WORKDIR}"; }
trap cleanup EXIT

# Black images, one A4 page and three A4 pages high at 72 dpi
python3 - "${WORKDIR}" << 'PY'
import struct, sys, zlib
def chunk(t, d):
    return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)
for name, height in (("one", 400), ("three", 2000)):
    open("%s/%s.png" % (sys.argv[1], name), "wb").write(b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", struct.pack(">IIBBBBB", 300, height, 8, 0, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress((b"\0" * 301) * height))
        + chunk(b"IEND", b""))
PY

# The pages by the number of their part of the image, "-" for a blank one
cat > "${WORKDIR}/pages.py" << 'PY'
import re, sys
data = open(sys.argv[1], "rb").read()
kids = re.search(rb"/Kids \[ ([^]]*)\]", data).group(1)
parts, pages = [], ""
for kid in re.findall(rb"(\d+) 0 R", kids):
    objs = re.findall(rb"\n%s 0 obj <</Type/Page (.*?)\nendobj" % kid, data, re.S)
    if len(objs) != 1:
        pages += "?"        # missing, or written twice
        continue
    contents = re.search(rb"/Contents (\d+)", objs[0])
    if contents and contents.group(1) not in parts:
        parts.append(contents.group(1))
    pages += str(parts.index(contents.group(1)) + 1) if contents else "-"
print(pages)
PY

status=0

# check IMAGE COPIES OPTIONS PAGES [FINAL-CONTENT-TYPE]
check() {
  local image="$1" copies="$2" options="$3" expected="$4" got
  local final="${5:-application/pdf}"
  local cases="${WORKDIR}/cases.txt" output="${WORKDIR}/output.pdf"

  rm -f "${output}"
  printf '%s\timage/png\t%s\t%s\tGeneric\tPDF Color 2\t1\t1\tapplication/pdf\t42\tcopies-user\tcopies-title\t%s\tPageSize=A4 ppi=72 outputorder=normal %s\timagetopdf\n' \
    "${WORKDIR}/${image}.png" "${output}" "${final}" "${copies}" "${options}" > "${cases}"

  "${TESTFILTERS}" "${cases}" > /dev/null

  got="$(python3 "${WORKDIR}/pages.py" "${output}")"

  if [[ "${got}" == "${expected}" ]]; then
    echo "PASS: ${image}.png, ${copies} copies, ${options}: ${got}"
  else
    echo "FAIL: ${image}.png, ${copies} copies, ${options}: got '${got}', expected '${expected}'" >&2
    status=1
  fi
}

# The printer makes the copies
check one 3 "sides=two-sided-long-edge Collate=True" "1"

SW="hardware-copies=false hardware-collate=false"
check one 3 "${SW}" "111"
check one 3 "${SW} Collate=True" "111"
check one 2 "${SW} sides=two-sided-long-edge" "1-1-"
check one 3 "${SW} sides=two-sided-long-edge Collate=True" "1-1-1-"
check three 2 "${SW}" "112233"
check three 2 "${SW} Collate=True" "123123"
check three 2 "${SW} sides=two-sided-long-edge" "123-123-"

# The printer makes copies, but does not collate them
check three 2 "hardware-copies=true hardware-collate=false Collate=True" "123123"

# libppd's pdftops makes the collated copies
check one 3 "${SW} Collate=True" "1" application/vnd.cups-postscript

# Reverse order, the blank page comes before the image
check one 2 "${SW} sides=two-sided-long-edge outputorder=reverse" "-1-1"

# One copy
check one 1 "sides=two-sided-long-edge" "1"
check one 1 "sides=two-sided-long-edge even-duplex=true" "1-"

exit "${status}"
