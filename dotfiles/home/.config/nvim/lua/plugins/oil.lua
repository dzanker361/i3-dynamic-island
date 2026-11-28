return {
  "stevearc/oil.nvim",
  dependencies = { "nvim-tree/nvim-web-devicons" },
  opts = {
    default_file_explorer = true, -- nahradí neo-tree jako výchozí
    view_options = {
      show_hidden = true, -- zobrazí dotfiles
    },
  },
  keys = {
    { "-", "<cmd>Oil<cr>", desc = "Otevřít oil (aktuální složka)" },
  },
}
