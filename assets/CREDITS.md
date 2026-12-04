# Créditos de assets

## Bits & Bots Art Pack

- **Autor:** MoikMellah
- **Licencia:** CC0 1.0 Universal (dominio público) — https://creativecommons.org/publicdomain/zero/1.0/
- **Origen:** https://opengameart.org/content/bits-bots-art-pack
- **Archivo recibido:** `bitsnbots.gfx_.zip`, entregado junto con `tasks.md`. El ZIP no incluye
  un archivo de licencia propio; la licencia y la autoría se documentan según la página de
  origen indicada arriba. No se conoce el nombre del archivo original publicado en
  OpenGameArt, por lo que no se indica.

Los archivos de `assets/bitsnbots/resource/` se extrajeron del ZIP sin modificar: mismos
nombres, mayúsculas, extensión BMP y contenido binario. No se convirtieron a PNG ni se
recolorearon. La eliminación del fondo magenta se hace solo en memoria al cargar.

### Archivos usados por la interfaz

| Archivo | Tamaño | Uso | SHA-256 |
|---|---|---|---|
| `images/botBlue.32x32.bmp` | 32x384 (12 fotogramas) | Robot R1 (ID 0) | `59a8f8bad6a9932afb94f66154f7a758e95fd876830d826b26ff1937b073cf00` |
| `images/botGreen.32x32.bmp` | 32x384 | Robot R2 (ID 1) | `f5875726d9e5a3466b22c37809b82665d6cece9c4a49b3a12a5ea9bf548b8848` |
| `images/botRed.32x32.bmp` | 32x384 | Robot R3 (ID 2) | `7f60ff73300e8db07d7988e2e32a77b184380ad7ed21c7f856b1ae522f9aca96` |
| `images/botViolet.32x32.bmp` | 32x384 | Robot R4 (ID 3) | `9c9cbbf106058a6875bbae71ac384cee43e7b3c73df3bb80f1ce395b9e27b539` |
| `images/goalBlue.32x32.bmp` | 32x128 (4 fotogramas) | Fondo de estación Charge | `b66637b8299c71321fe9119a2274f158051bb971831775b1d3009306285a40d0` |
| `images/goalGreen.32x32.bmp` | 32x128 | Fondo de estación Delivery | `6a73d301ba8ea2ae564e33215c7c34c3d0d2f9a6fd5ce4ccea6d11ecaa2fb1f2` |

El resto de archivos del pack (16x32, `bits`, `bots`, `and`, `buttons`, `goalRed`,
`goalViolet`, `tiles/sampleTiles.64x64.bmp`) se conservan tal cual pero no se usan.
Las estanterías, mercancías y el suelo se dibujan con primitivas de Raylib.
