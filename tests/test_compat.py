"""Host-only conformance regression for the original CW1 wire layout and local table.

The CMAC fixture is independently calculated for a public test key. The host
shim checks the exact 43 input bytes and supplies that known full CMAC; the
production crypto backend is compiled separately in the ESP-IDF build.
"""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
BODY = "0100bb142b2fb77d0cffff6553f100007b000030d400004f1a00009c40fffffd12fffffb1e000001f42328"
FULL_CMAC = "99988eb2cfa55bc475eee3c3ae8a4b66"


def c_bytes(hex_value):
    return ",".join(f"0x{x:02x}" for x in bytes.fromhex(hex_value))


def run():
    with tempfile.TemporaryDirectory(prefix="cw1-host-") as directory:
        root = Path(directory)
        for name in ("cw1_config.h", "state.h", "protocol.h", "protocol.c",
                     "neighbors.h", "neighbors.c"):
            shutil.copyfile(ROOT / "main" / name, root / name)
        stubs = {
            "esp_idf_version.h": "#define ESP_IDF_VERSION_MAJOR 5\n",
            "secrets.h": "#define TEAM_KEY_BYTES {" + c_bytes(bytes(range(16)).hex()) + "}\n",
            "time_sync.h": "#include <stdint.h>\nint64_t time_now_us(void);\n",
            "esp_mac.h": "#define MAC2STR(a) (a)[0],(a)[1],(a)[2],(a)[3],(a)[4],(a)[5]\n",
            "arpa/inet.h": """#pragma once
#include <stdint.h>
static inline uint16_t htons(uint16_t x) { return (uint16_t)((x >> 8) | (x << 8)); }
static inline uint32_t htonl(uint32_t x) { return __builtin_bswap32(x); }
#define ntohs htons
#define ntohl htonl
""",
            "mbedtls/constant_time.h": """#include <string.h>
#define mbedtls_ct_memcmp memcmp
""",
            "mbedtls/cmac.h": f"""#include <stdint.h>
#include <stddef.h>
#include <string.h>
typedef int mbedtls_cipher_info_t;
#define MBEDTLS_CIPHER_AES_128_ECB 1
static inline const int *mbedtls_cipher_info_from_type(int type) {{
    static int cipher = 1;
    return type == 1 ? &cipher : 0;
}}
static inline int mbedtls_cipher_cmac(const int *cipher, const uint8_t *key,
    size_t bits, const uint8_t *data, size_t length, uint8_t *out) {{
    static const uint8_t body[43] = {{{c_bytes(BODY)}}};
    static const uint8_t full[16] = {{{c_bytes(FULL_CMAC)}}};
    if (!cipher || bits != 128 || key[15] != 15 || length != sizeof body ||
        memcmp(data, body, sizeof body)) return -1;
    memcpy(out, full, sizeof full);
    return 0;
}}
""",
        }
        for name, data in stubs.items():
            path = root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(data, encoding="utf-8")
        (root / "test.c").write_text(f"""
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "neighbors.h"

const uint8_t team_id = 187;
uint8_t me[6] = {{0x14,0x2b,0x2f,0xb7,0x7d,0x0c}};
static int64_t monotonic = 1000;
int64_t now_ms(void) {{ return monotonic; }}
int64_t time_now_us(void) {{ return 1700000000123000LL; }}

int main(void) {{
    static const uint8_t expected[47] = {{{c_bytes(BODY+FULL_CMAC[-8:])}}};
    Drone drone = {{.pos={{12.5f,20.25f,40}}, .vel={{1.25f,-0.75f,0.5f}}, .yaw=M_PI/2}};
    Packet packet;
    assert(protocol_init());
    assert(pack_state(&packet, drone, 65535));
    assert(memcmp(&packet, expected, sizeof expected) == 0);
    puts("PASS wire: 47 bytes, big endian, signed body velocity, low 32-bit CMAC");

    uint8_t b[6] = {{0x90,0x15,0x06,0xd5,0xd3,0x80}};
    memcpy(me,b,6);
    Table table = {{0}};
    int64_t utc = time_now_us()/1000;
    assert(accept_packet(&table,&packet,sizeof packet,utc) == NULL);
    assert(elect(&table) == 0);
    assert(fabsf(table.row[0].drone.vel.x-1.25f) < 0.001f);
    assert(fabsf(table.row[0].drone.vel.y+0.75f) < 0.001f);
    assert(!strcmp(accept_packet(&table,&packet,sizeof packet,utc),"REPLAY"));
    assert(table.row[0].heard_ms == 1000);
    assert(!strcmp(accept_packet(&table,&packet,sizeof packet-1,utc),"LENGTH"));
    assert(!expire_neighbors(&table,17999,false));
    assert(expire_neighbors(&table,18000,false));
    assert(elect(&table) == -1);
    assert(!strcmp(accept_packet(&table,&packet,sizeof packet,utc),"TIME"));
    puts("PASS neighbors: accepted state, replay leaves table unchanged, expiry and stale rejoin");
    return 0;
}}
""", encoding="utf-8")
        exe = root / ("test.exe" if os.name == "nt" else "test")
        subprocess.run(["gcc", "-std=gnu11", "-I", str(root), str(root / "test.c"),
                        str(root / "protocol.c"), str(root / "neighbors.c"), "-lm",
                        "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    run()
