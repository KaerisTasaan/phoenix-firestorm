# Inventory session draw

This page states the draw and circuit behavior of a logged-in viewer that runs inventory LEAP work.

## Why this change exists

The original main loop runs network idle, then draws the 3D world when the window is active, visible, and not minimized, and `HeadlessClient` is off. Before the agent is in world, that draw shows the startup UI.

A slow 3D world draw delays the next network idle.

The viewer drops the region circuit when the time since the last received ping reply exceeds 100 seconds.

Inventory LEAP work needs login, session commands, inventory commands, and user Inventory fetch. That work does not need a live 3D view.

## Required behavior

While the agent is logged in, the viewer processes inbound circuit pings and replies to the circuit pings that the viewer sends. The viewer does that work often enough that the time since the last received ping reply stays under 100 seconds.

Session commands continue to work.

Inventory commands continue to work.

User Inventory fetch continues to work.

A default install sets `HeadlessClient` on.

When `HeadlessClient` is on, 3D world draw stays off.

A saved `HeadlessClient` value in user settings overrides that default.
