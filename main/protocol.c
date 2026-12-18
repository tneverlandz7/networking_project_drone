#include <math.h>
#include <string.h>
#include <arpa/inet.h>
#include "esp_idf_version.h"
#if ESP_IDF_VERSION_MAJOR >= 6
#include "psa/crypto.h"
#else
#include "mbedtls/cmac.h"
#endif
#include "time_sync.h"
#include "secrets.h"
#include "protocol.h"

static const uint8_t key[] = TEAM_KEY_BYTES;
_Static_assert(sizeof(key) == 16, "AES-128 team key length");
#if ESP_IDF_VERSION_MAJOR >= 6
static mbedtls_svc_key_id_t cmac_key;
#endif

// Initialize before either network task can authenticate state.
bool protocol_init(void)
{
    if (memcmp(key, (uint8_t[16]){0}, 16) == 0) return false;
#if ESP_IDF_VERSION_MAJOR >= 6
    psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attr, PSA_KEY_TYPE_AES);
    psa_set_key_bits(&attr, 128);
    psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_SIGN_MESSAGE);
    psa_set_key_algorithm(&attr, PSA_ALG_CMAC);
    bool ready = psa_crypto_init() == PSA_SUCCESS &&
                 psa_import_key(&attr, key, sizeof key, &cmac_key) == PSA_SUCCESS;
    psa_reset_key_attributes(&attr);
    return ready;
#else
    return true;
#endif
}

// 用组密钥给前 43 字节计算认证标签。按班级约定只保留最后 4 字节。
bool make_tag(const Packet *p, uint8_t tag[4])
{
    uint8_t full[16];
#if ESP_IDF_VERSION_MAJOR >= 6
    size_t size = 0;
    if (psa_mac_compute(cmac_key, PSA_ALG_CMAC, (const uint8_t *)p, STATE_BODY_BYTES,
                        full, sizeof full, &size) != PSA_SUCCESS || size != sizeof full)
        return false;
#else
    const mbedtls_cipher_info_t *aes = mbedtls_cipher_info_from_type(MBEDTLS_CIPHER_AES_128_ECB);
    if (!aes || mbedtls_cipher_cmac(aes, key, 128, (const uint8_t *)p, STATE_BODY_BYTES, full) != 0)
        return false;
#endif
    memcpy(tag, full + 12, 4);
    return true;
}

// 从最新位置生成报文。米转毫米。速度从世界坐标转成机身的前、左、上三个方向。
bool pack_state(Packet *p, Drone d, uint16_t seq)
{
    int64_t ms = time_now_us() / 1000;
    float c = cosf(d.yaw), s = sinf(d.yaw);
    int angle = lroundf(d.yaw * 18000 / M_PI);  // 百分之一度
    p->version = 1;
    p->flags = 0;
    p->team = team_id;
    memcpy(p->id, me, 6);
    p->seq = htons(seq);
    p->seconds = htonl(ms / 1000);
    p->millis = htons(ms % 1000);
    p->x = htonl(lroundf(1000 * d.pos.x));
    p->y = htonl(lroundf(1000 * d.pos.y));
    p->z = htonl(lroundf(1000 * d.pos.z));
    p->forward = htonl(lroundf(1000 * (c*d.vel.x + s*d.vel.y)));
    p->left = htonl(lroundf(1000 * (-s*d.vel.x + c*d.vel.y)));
    p->up = htonl(lroundf(1000 * d.vel.z));
    p->heading = htons((angle + 36000) % 36000);
    return make_tag(p, p->tag);
}
