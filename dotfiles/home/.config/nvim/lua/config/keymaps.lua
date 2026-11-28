-- Keymaps are automatically loaded on the VeryLazy event
-- Default keymaps that are always set: https://github.com/LazyVim/LazyVim/blob/main/lua/lazyvim/config/keymaps.lua
-- Add any additional keymaps here

-- Tento řádek na začátku souboru MUSÍ být
local keymap = vim.keymap

vim.keymap.set("n", "<leader>w", "<cmd>w<cr>", { desc = "Uložit" })
vim.keymap.set("n", "<leader>q", "<cmd>q<cr>", { desc = "Zavřít" })

-- Select all
keymap.set("n", "<C-a>", "gg<S-v>G")

-- New tab
keymap.set("n", "te", ":tabedit")
keymap.set("n", "<tab>", ":tabnext<Return>", opts)
keymap.set("n", "<s-tab>", ":tabprev<Return>", opts)
