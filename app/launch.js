// ---- as an app on a computer: installing it, and what it is opened with ----
// Chrome and Edge offer the installation, and hand over files that were opened with a double click. Safari has "Add to Dock".
const Launch = {
  first: location.href, // the address that this window was opened with. Starting up takes care of it
  offer: null, // what the browser's own question is asked with
  files: !isPhone && 'launchQueue' in window && 'files' in (window.LaunchParams?.prototype || {}),
  installed: () => !isPhone && !matchMedia('(display-mode:browser)').matches && !document.fullscreenElement,
  dock: !isPhone && location.protocol == 'https:' && window == top && /Macintosh.*Version\/[\d.]+ Safari/.test(navigator.userAgent),
  // the part of the settings about it. Nothing where there is nothing to offer
  parts() {
    const gives = 'its own window and icon, and opens without a connection',
      says = this.installed()
        ? this.files && '<p>Prong is installed. A double click on a .z64, .n64 or .v64 file plays it here.</p>'
        : this.offer
          ? `<p>As an app, Prong has ${gives}. A double click on a .z64, .n64 or .v64 file plays it.</p>
            <div class="list"><button data-do="install">Install Prong</button></div>`
          : this.dock && `<p>Choose File and then Add to Dock. Prong gets ${gives}.</p>`;
    return says ? `<h3>Prong as an app</h3>${says}` : '';
  },
  async install() {
    const offer = this.offer;
    this.offer = null; // it can only be asked once. After a no, the browser brings a new one
    tellReady();
    await offer?.prompt();
  },
  // The files go into the library. A single one is played, which is what a double click is for.
  async open(files) {
    const added = await addFiles(files, true),
      game = added[0],
      here = game && Player.game?.id == game.id && !$('player').hidden;
    if (!game) return;
    if (added.length > 1) return toast(`${added.length} cartridges are in your library.`);
    if (Net.room || Player.busy) return !here && toast(`${game.name} is in your library. This game goes on.`);
    if (here) {
      if ($('sheet').open) return $('sheet').close();
      return Player.running || run();
    }
    if ($('sheet').open) {
      sheet.closed = null;
      closeSheet();
    }
    if (!$('player').hidden) await leave();
    // leaving can end with a question about what the last game has saved
    if ($('sheet').open) return toast(`${game.name} is in your library.`);
    await play(game, { resume: 'auto' });
  },
  async join(code) {
    if (Net.room || Player.busy) return toast(`You are playing together. Leave this game to join room ${code}.`);
    if (!$('player').hidden) await leave();
    await meetAt(code);
  },
  listen() {
    if (!this.files) return;
    launchQueue.setConsumer(async launch => {
      try {
        if (launch.files?.length) return await this.open(await Promise.all([...launch.files].map(f => f.getFile())));
        const code = launch.targetURL != this.first && roomIn(launch.targetURL || '');
        this.first = '';
        if (code) await this.join(code);
      } catch (error) {
        oops(error);
      }
    });
  },
};
if (!isPhone) {
  addEventListener('beforeinstallprompt', e => {
    e.preventDefault();
    Launch.offer = e;
    tellReady();
  });
  addEventListener('appinstalled', () => {
    Launch.offer = null;
    tellReady();
    toast('Prong is installed. You find it with your other apps.');
  });
}
