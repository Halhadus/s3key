if(NOT DEFINED ENV{S3KEY_GENERATED})
    message(FATAL_ERROR "Use python3 tools/build.py; owner public key is required")
endif()
idf_component_register(SRCS "main.c" "selftest.c" "codec.c" "credentials.c" "ctap.c" "u2f.c" "storage.c" "ed25519.c" "sha256_bridge.c" "crypto_esp.c" "hardware_crypto.c" "crypto_service.c" "arkg.c" "monocypher_sha512.c" "platform_esp.c" "presence.c" "touch_esp.c" "power_esp.c" "sealing.c" "transport.c" "usb_esp.c" "ccid.c" "ccid_usb.c" "smartcard.c" "objects.c" "card_keys.c" "openpgp.c" "piv.c" "oath.c" "board.c" "update_esp.c" "../third_party/monocypher/monocypher.c" "../third_party/bearssl/aes_ct.c" "../third_party/bearssl/aes_ct_enc.c" "../third_party/bearssl/aes_ct_dec.c" "../third_party/bearssl/aes_ct_cbcenc.c" "../third_party/bearssl/aes_ct_cbcdec.c" "../third_party/monocypher/monocypher-ed25519.c" "../third_party/tinycrypt/source/hmac.c" "../third_party/tinycrypt/source/hmac_prng.c" "../third_party/tinycrypt/source/utils.c" INCLUDE_DIRS "." "$ENV{S3KEY_GENERATED}" "../third_party/monocypher" "../third_party/tinycrypt/include" "../third_party/bearssl" "../third_party/bearssl/inc" REQUIRES usb esp_psram mbedtls esp_app_format esp_timer app_update esp_partition esp_hw_support bootloader_support efuse esp_driver_gpio esp_driver_rmt esp_driver_touch_sens esp_driver_tsens esp_pm tinyusb)
target_compile_options(${COMPONENT_LIB} PRIVATE -include "${CMAKE_CURRENT_LIST_DIR}/idf_compat.h" -Wno-misleading-indentation -Wno-unused-function)

target_compile_definitions(${COMPONENT_LIB} PRIVATE S3KEY_SHA512_EXTERNAL BR_LE_UNALIGNED=0 BR_BE_UNALIGNED=0)
# Retain public crypto entry points when linking the firmware.
set(S3KEY_CRYPTO_API s3_ec_size s3_ec_generate s3_ec_public s3_ec_sign s3_ec_verify s3_ecdh s3_scalar_reduce s3_scalar_add s3_point_add s3_digest s3_hmac s3_hkdf s3_pbkdf2 s3_aes s3_cmac s3_gcm s3_des3 s3_x25519_public s3_x25519 s3_rsa_raw s3_ed25519_verify s3_rsa_generate s3_rsa_import s3_rsa_signature s3_rsa_check s3_rsa_decipher s3_rsa_encipher s3_rsa_encode_sha256 s3_ds_sign s3_ds_sign_sha256 s3_sha512_t s3_efuse_hmac)
foreach(api IN LISTS S3KEY_CRYPTO_API)
    target_link_options(${COMPONENT_LIB} INTERFACE "LINKER:--undefined=${api}")
endforeach()

if(CONFIG_S3KEY_TOUCH_GPIO EQUAL CONFIG_S3KEY_PRESENCE_GPIO OR CONFIG_S3KEY_TOUCH_GPIO EQUAL CONFIG_S3KEY_SECOND_BUTTON_GPIO OR CONFIG_S3KEY_TOUCH_GPIO EQUAL CONFIG_S3KEY_RGB_GPIO)
    message(FATAL_ERROR "Capacitive presence GPIO must differ from button and LED GPIOs")
endif()
