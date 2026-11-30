#pragma once

// Lista de icones vetoriais do Vertex Editor (desenhados em EditorTheme.cpp).
// Fica separada para que modulos sem Dear ImGui possam citar um icone.

namespace VertexEditor
{
    enum class VxIcon : int
    {
        None,
        // controles
        Play, Pause, Stop, Step, Plus, Move, Rotate, Scale, Local, Magnet, Grid, Gamepad, Camera, Search,
        // arquivos
        Folder, FolderOpen, File, Scene, Model, Image, Sound, Script, Font, Prefab, Project,
        // objetos e secoes do inspetor
        Empty, Cube, Sphere, Plane, Cylinder, Triangle, Light, Sun, Spot, Terrain, Car, Particles, Joint,
        Material, Collider, Body, Animation, Gear, List, Globe, Shadow, Sky, Fog, Sliders, Brush,
        // paineis e estado
        Hierarchy, Inspector, Console, Eye, EyeOff, Info, Warning, Error,
        // ferramentas de terreno
        TerrainRaise, TerrainLower, TerrainSmooth, TerrainFlatten, TerrainNoise, TerrainTerrace,
        TerrainErode, TerrainHole, TerrainPaint, TerrainRamp, TerrainFoliage, Water,
        // editor (barras, menus, navegador)
        Undo, Redo, Save, NewFile, Import, Build, Lock, Unlock, Wireframe, Lit, ListView, GridView,
        ArrowLeft, ArrowRight, ChevronRight, Tools, Layout, Trash, Copy, Pencil, Viewport, Keyboard,
        Palette, Check, Star,
        // mecanicas (Gameplay Composer)
        Mechanic, Door, Hand, Coin, Bag, Zone, Power, Link,
        // vida, combate e navegacao
        Heart, Enemy, Damage, Route,
        // personagem (Smart Setup)
        Player
    };
}
