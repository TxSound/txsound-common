#pragma once

// Clave publica de TxSound para verificar licencias (RSA-2048, generada con "TxLicencias claves"
// el 4 dic 2026). Con la clave rellena, los plugins exigen licencia: sin una .txlic valida para
// el equipo funcionan en modo demo. La clave PRIVADA nunca va al repositorio.
namespace tx::lic
{
inline constexpr const char* publicKeyText =
    "5,"
    "aefacb500f0ee837831d5d82b6e8537dc72f458f32d7fd67c96da1dedc8664aa"
    "ac20fe48630870f5839ad071f3227adab228693b8cd71bcbcceea2904cc9d67d"
    "462a39dec47d8a64e4c43cad321b5a2b36ff35beb3df90068c1cc724609f6f14"
    "f0df568dc5131a2e97156a121414ced4ff026aac887be694f978e1b14e01ea0d"
    "c1ef47bc01e4b3e59d85e96f7af0e0216b82321d4550d332d9afeb9dc58d1b68"
    "ebadbacf3262c7d7ca1b6c29f6c09f2f624582507c356f8aecd457cbbaf006ff"
    "6cd0bfb041daaaf98e8dc09ad9e4b663fe93ad8d9b106e3d72d1533823032d17"
    "d66eec91e3d1fdfa5b7f9aa4f5ebda828f750aa9d17e5150b2c4743566b7d2dd";
}
