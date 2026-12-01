# Third-Party Notices & Attributions

## Visual Assets (`assets/`)

* **Welcome Screen Mascot & Application Icon:**
  Created by **rogmax** for *Manga Reader* (AI-assisted artwork). Provided for use with official builds and forks of this project.
* **UI Folder Icons:**
  [Open folder](https://flaticon.com) and [Upload folder](https://flaticon.com) icons created by **NajmunNahar - Flaticon**, used under the Flaticon Free License with attribution.
* **Custom Fonts (Optional):**
  No third-party font files are bundled in this repository. Users may place their own `.ttf` font inside `assets/` for custom/CJK typography support.

---

## Third-Party Libraries & Plugins

This project dynamically links to and/or provides optional plugins for the following open-source libraries, each governed by its respective license:

| Library / Plugin | Purpose | License |
| :--- | :--- | :--- |
| **SDL3 & SDL3_ttf** | Windowing, rendering, input & font engine | zlib License |
| **libarchive** (`archive_libarchive`) | `.cbz`, `.zip`, `.cbr`, `.rar`, `.cb7`, `.7z` support | BSD 2-Clause |
| **MuPDF** (`archive_pdf`) | `.pdf`, `.epub`, `.xps`, `.fb2` support | GNU AGPLv3 |
| **libpng** (`decoder_png`) | PNG decoding | libpng License |
| **libjpeg-turbo** (`decoder_jpg`) | JPEG decoding | IJG / Modified BSD 3-Clause |
| **libwebp** (`decoder_webp`) | WebP decoding | BSD 3-Clause |
| **libavif** (`decoder_avif`) | AVIF decoding | BSD 2-Clause |
| **libjxl** (`decoder_jxl`) | JPEG XL decoding | BSD 3-Clause |
| **libtiff** (`decoder_tiff`) | TIFF decoding | libtiff License |
| **giflib** (`decoder_gif`) | GIF decoding | MIT License |

> **Distribution Note:** When distributing pre-compiled binary releases that include the MuPDF plugin (`archive_pdf`), redistributors must comply with the terms of the **GNU Affero General Public License v3 (AGPL-3.0)** for that module.
