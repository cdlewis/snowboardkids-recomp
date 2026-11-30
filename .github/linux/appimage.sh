set -e

ARCH=$(uname -m)
LINUX_DEPLOY_ARCH=$(uname -m)

if [ "$ARCH" = "x86_64" ]; then
  ARCH="x86_64"
  LINUX_DEPLOY_ARCH="x86_64"
elif [ "$ARCH" = "aarch64" ]; then
  ARCH="arm_aarch64"
  LINUX_DEPLOY_ARCH="aarch64"
else
  echo "Unsupported architecture: $ARCH"
  exit 1
fi

curl -sSfLO "https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-$LINUX_DEPLOY_ARCH.AppImage"
curl -sSfLO "https://github.com/linuxdeploy/linuxdeploy-plugin-gtk/raw/master/linuxdeploy-plugin-gtk.sh"

chmod a+x linuxdeploy*

mkdir -p AppDir/usr/bin
cp cmake-build/SnowboardKidsRecompiled AppDir/usr/bin/ || exit 1
cp -R cmake-build/assets AppDir/usr/bin/ || exit 1
cp cmake-build/recompcontrollerdb.txt AppDir/usr/bin/ || exit 1
cp icons/512.png AppDir/SnowboardKidsRecompiled.png
cp .github/linux/SnowboardKidsRecompiled.desktop AppDir/

"./linuxdeploy-$LINUX_DEPLOY_ARCH.AppImage" --appimage-extract
mv squashfs-root/ deploy
./deploy/AppRun --appdir=AppDir/ -d AppDir/SnowboardKidsRecompiled.desktop -i AppDir/SnowboardKidsRecompiled.png -e AppDir/usr/bin/SnowboardKidsRecompiled --plugin gtk
# The GTK plugin's pixbuf cache uses bare module names. dlopen does not
# search the loaders directory, so SVG icon themes can abort the file chooser.
cp .github/linux/pixbuf-loader-path.sh AppDir/apprun-hooks/
sed -i '/^source .*linuxdeploy-plugin-gtk.sh/a source "$this_dir"/apprun-hooks/pixbuf-loader-path.sh' AppDir/AppRun
sed -i 's/exec/#exec/g' AppDir/AppRun
echo 'if [ -f "portable.txt" ]; then' >> AppDir/AppRun
echo '    APP_FOLDER_PATH=$PWD' >> AppDir/AppRun
echo '    cd "$this_dir"/usr/bin/' >> AppDir/AppRun
echo '    APP_FOLDER_PATH=$APP_FOLDER_PATH ./SnowboardKidsRecompiled' >> AppDir/AppRun
echo 'else' >> AppDir/AppRun
echo '    cd "$this_dir"/usr/bin/' >> AppDir/AppRun
echo '    ./SnowboardKidsRecompiled' >> AppDir/AppRun
echo 'fi' >> AppDir/AppRun

rm -rf AppDir/usr/lib/libgmodule*
rm -rf AppDir/usr/lib/gio/modules/*.so
rm -rf AppDir/usr/lib/libwayland*

LDAI_OUTPUT="SnowboardKidsRecompiled-$LINUX_DEPLOY_ARCH.AppImage" \
  ./deploy/usr/bin/linuxdeploy-plugin-appimage --appdir=AppDir
test -s "SnowboardKidsRecompiled-$LINUX_DEPLOY_ARCH.AppImage"
