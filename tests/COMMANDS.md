## 4. Comandos de uso

* **Compilar proyecto + tests:**
  ```bash
  cmake -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release
  cmake --build build-release
  ```

* **Ejecutar un test específico por separado:**
  ```bash
  ctest --test-dir build-release -R unit_config --output-on-failure
  ```

* **Ejecutar solo unitarios o solo integración:**
  ```bash
  ctest --test-dir build-release -L unit --output-on-failure
  ctest --test-dir build-release -L integration --output-on-failure
  ```

* **Generar paquete portable** (ejecuta todos los tests automáticamente antes de copiar archivos):
  ```bash
  cmake --install build-release --prefix "Manga Reader_v1.0"
  ```
