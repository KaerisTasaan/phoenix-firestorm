# MCP inventory session draw

This page states why this fork keeps the region circuit alive during MCP inventory work.

## Why this change exists

The original main loop draws the 3D world on each frame. That draw holds the main loop. The viewer then processes circuit messages too rarely to answer a circuit ping.

The original circuit timeout is 100 seconds. A missed ping reply for that period drops the circuit and logs the agent out.

MCP inventory work needs login, inventory commands, and user Inventory fetch. That work does not need a live 3D view.

## Required behavior

The MCP inventory session keeps the region circuit alive while login, inventory commands, or user Inventory fetch run.

The viewer answers each circuit ping before the 100 second circuit timeout.

Login commands continue to work.

Inventory commands continue to work.

User Inventory fetch continues to work.

A default install sets `HeadlessClient` on.

When `HeadlessClient` is on, 3D world draw stays off.

A saved `HeadlessClient` value in user settings overrides that default.
