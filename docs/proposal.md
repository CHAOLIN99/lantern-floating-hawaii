# CS 655 Project Proposal: Real-Time Fireplace Simulation

Oct 10, 2026&#32;

## Project Summary

I will build a real-time 3D fireplace scene in C++ and OpenGL, where the fire and smoke are created with a particle system. The scene is a cozy holiday fireplace with burning logs and a flickering glow, fitting the Thanksgiving and Christmas season. The project combines two course topics: particle systems and fire/smoke.

## Goals

- Build a particle system that spawns, moves, ages and recycles particles
- Create fire that rises, flickers, and fades from yellow to orange to red
- Add smoke that rises slowly, grows larger and fades out
- Light the fireplace with a flickering point light
- Run in real time with a few thousand particles

## Approach

Each particle has a position, velocity, color, size and lifetime. Fire particles rise with a small random motion and are drawn as soft, camera-facing sprites with additive blending so they glow. Smoke uses regular transparency. The fireplace and logs use Phong shading, and a point light inside the fire changes brightness each frame. A small on-screen panel will let me adjust flame size and particle count.

## Tools

C++, OpenGL with GLSL shaders, GLFW, GLAD, GLM and Dear ImGui.

## Stretch Goals

Embers and sparks, holiday decorations such as stockings or a small tree, and a wind effect that bends the flames.

## Deliverables

Source code, a short demo video, and a brief report with screenshots.
