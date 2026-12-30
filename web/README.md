# Web setup · 网页配置台

Node.js 22, npm and the extracted [RC3 UI3a ZIP](https://github.com/caoqianism/yoke-flight-radar/releases/tag/v1.0.0-rc3-ui3a) are required for development. Run from this directory. 网站用户直接打开 [Pages](https://caoqianism.github.io/yoke-flight-radar/)，无需构建。

```sh
npm ci --ignore-scripts
npm run build -- /path/to/unpacked-rc3-ui3a
npm test
python3 -m http.server 8080 --bind 127.0.0.1 --directory dist
```

Use a clean output directory. The build checks three pinned RC3 UI3a hashes and bundles the serial flasher locally. Preview at http://127.0.0.1:8080/ with `?lang=en` or `?lang=zh`. Test on a spare board before broader deployment.

Pages serves the root of the `gh-pages` branch. Publish only the generated files from a clean `dist` including `.nojekyll`. The main branch contains source. Never publish backups, local configurations or private maps.

网页源代码在 main，站点从 gh-pages 根目录发布。仅发布全新构建目录的产物。更换固件时，须核对分区、串口协议及三份镜像的 SHA-256，并更新版本说明。
