# Blasphemous ASCII

Fondo de pantalla animado de **Blasphemous** para Hyprland. El Penitente aparece dibujado con caracteres ASCII, con brasas y destellos rojos sobre un fondo negro. La animación dura 8 segundos y se repite en bucle, a 1920 × 1080 y 30 FPS, sin audio.

![El Penitente de Blasphemous dibujado con caracteres ASCII, con brasas y lágrimas rojas](blasphemous_ascii_preview.png)

[Descargar el vídeo MP4](./blasphemous_ascii_loop.mp4) · [Descargar la imagen estática](./blasphemous_ascii_preview.png)

## Instalar en Hyprland

Si ya usas otro gestor de fondos, deténlo antes de activar este para evitar que ambos ocupen la capa de fondo.

1. Instala las dependencias de compilación y reproducción. En Arch Linux:

   ```sh
   sudo pacman -S --needed git gcc pkgconf wayland wayland-protocols ffmpeg lz4
   ```

   En otras distribuciones, instala Bash, GCC, pkg-config, `wayland-scanner`, `wayland-protocols` y las bibliotecas de desarrollo de Wayland, FFmpeg (`libavformat`, `libavcodec`, `libavutil`, `libswscale`) y LZ4.

2. Clona y ejecuta desde una terminal de tu sesión de Hyprland:

   ```sh
   git clone https://github.com/pololi15/blasphemous-ascii.git
   cd blasphemous-ascii
   ./fondo_blasphemous.sh
   ```

El script compila el reproductor al ejecutarlo por primera vez y lo inicia como servicio de usuario de systemd. El vídeo se recorta desde el centro si la proporción del monitor difiere de 16:9. El reproductor usa los protocolos Wayland `wlr-layer-shell` y `wp_viewporter`.

Para probarlo en la terminal y detenerlo con **Ctrl+C**, ejecuta `./fondo_blasphemous.sh --foreground`. Ese modo funciona sin systemd.

### Inicio automático

Usa la ruta absoluta de tu copia, con comillas si contiene espacios. Si ya tienes un bloque de inicio, agrega el comando dentro de ese bloque.

En `hyprland.conf`:

```ini
exec-once = bash "$HOME/Imágenes/blasphemous-ascii/fondo_blasphemous.sh"
```

En una configuración Lua de Hyprland:

```lua
hl.on("hyprland.start", function ()
    hl.exec_cmd('bash "$HOME/Imágenes/blasphemous-ascii/fondo_blasphemous.sh"')
end)
```

### Detener el fondo y ver errores

```sh
systemctl --user stop blasphemous-ascii.service
journalctl --user -u blasphemous-ascii.service -b -n 30
```

Si quieres comprobar que el vídeo se decodifica y vuelve al primer fotograma, ejecuta `./fondo_blasphemous.sh --test`. Esta prueba no necesita una sesión gráfica.

## Usar el fondo en otro escritorio

Abre el MP4 en la aplicación de fondos animados de tu escritorio y activa la repetición. Para un fondo fijo, selecciona el PNG desde los ajustes de apariencia.

## Volver a generar la animación

El vídeo incluido está listo para reproducir. Para editar el render, necesitas Python 3 con NumPy y Pillow, la fuente DejaVu Sans Mono Bold y FFmpeg con `libx264`. El generador usa como entrada la ilustración original de 2560 × 1440, que debes colocar junto al script con el nombre `wallpaperflare.com_wallpaper (1).jpg`.

```sh
python3 blasphemous_ascii.py --preview 60  # Actualiza el PNG con el fotograma 60
python3 blasphemous_ascii.py               # Vuelve a generar el MP4
```

## Créditos

Proyecto de fans realizado por **pololi15**. **Blasphemous** es un videojuego desarrollado por **The Game Kitchen** y publicado por **Team17**. El personaje y el universo pertenecen a sus respectivos titulares. [Ficha oficial del juego en Steam](https://store.steampowered.com/app/774361/Blasphemous/).

La ilustración base se obtuvo de WallpaperFlare. El tratamiento ASCII, los efectos y el reproductor forman parte de este proyecto de fans.
