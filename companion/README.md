# Aisle companion plugin

A bar widget for the Omarchy shell that puts Aisle one click away:

- **Aisle installed:** click to open Aisle (on the Updates tab when updates are
  waiting). The badge shows the number of pending updates from
  `aisle updates --json`, checked every two hours, and Aisle refreshes it
  after every install, removal or update (`omarchy-shell tomgreen.aisle refresh`).
- **Aisle not installed:** click to install it with Omarchy's own app
  installer (`omarchy-install-app Aisle aisle`). This needs the `aisle`
  package in a repository Omarchy can install from.

Right click checks again. The plugin runs no package commands of its own;
all of that happens in Aisle's shelf.

Install it locally with `omarchy plugin add <path-to-this-folder>` and enable
it in the bar, or validate it with `omarchy plugin validate .`.
