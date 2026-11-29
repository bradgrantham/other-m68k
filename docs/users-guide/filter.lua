-- Pandoc filter for the user's guide (Markdown -> Typst).
--
--   ```{.screen session=NAME}     the captured screen build/screens/NAME.txt (see screens.py);
--                                 one with lines longer than 53 characters is an 80-column screen
--   ```{.listing file=card/X.BAS} a program listing, read from the file the sessions run
--   ::: curious / try / careful   the three kinds of box (guide.typ defines them)
--   [ESC]{.key}                   a key cap
--   ![caption](shots/x.png)       pictures live under build/, at /build/... for Typst
--
-- The index (guide.typ gathers the entries and 17-index.md prints them):
--   ## The clock {ix="clock; `date`"} entries for the page a section starts on; `;` separates
--                                     entries, `main!sub` is a sub-entry, backticks mark code
--   []{.ix t="RESET button"}          entries for the page this point lands on
--   ::: {.ixrows kind=basic}          around a table: the commands or BASIC words in the first
--   ::: {.ixrows kind=monitor}        column of each row are indexed, row by row

local function read(path)
  local f = io.open(path)
  if not f then error("filter.lua: cannot read " .. path .. " (run screens.py)") end
  local s = f:read("a")
  f:close()
  return s
end

function CodeBlock(el)
  -- ```{.listing file=card/NAME.BAS}: the file itself, so the listing shown is the one that ran
  if el.classes:includes("listing") and el.attributes.file then
    local text = read(el.attributes.file):gsub("\r", "")
    return pandoc.CodeBlock(text:gsub("\n+$", ""), pandoc.Attr("", { "listing" }))
  end
  if el.classes:includes("screen") and el.attributes.session then
    -- a screen captured after `mode 640` can have lines of up to 80 characters; guide.typ sets
    -- those smaller, on the gray of that mode
    local text = read("build/screens/" .. el.attributes.session .. ".txt")
    local class = "screen"
    for line in text:gmatch("[^\n]+") do
      if #line > 53 then class = "screen80" end
    end
    return pandoc.CodeBlock(text:gsub("\n+$", ""), pandoc.Attr("", { class }))
  end
end

-- "a; b!c" -> #ix("a", "b!c")
local function ix_call(terms)
  local out = {}
  for t in terms:gmatch("[^;]+") do
    t = t:gsub("^%s+", ""):gsub("%s+$", "")
    if t ~= "" then out[#out + 1] = '"' .. t:gsub("\\", "\\\\"):gsub('"', '\\"') .. '"' end
  end
  return "#ix(" .. table.concat(out, ", ") .. ")"
end

function Header(el)
  local terms = el.attributes.ix
  if terms then
    el.attributes.ix = nil
    return { el, pandoc.RawBlock("typst", ix_call(terms)) }
  end
end

-- The word to index from a piece of code in the first column of a reference table: the
-- leading capitals of a BASIC statement ("SPRITE DEFINE n, x" -> SPRITE DEFINE), or the
-- leading small letters of a monitor command ("cd [PATH]" -> cd).  Placeholders such as
-- NAME or name$ give nothing.
local function ix_word(code, kind)
  if kind == "monitor" then return code:match("^[a-z]+") end
  local w = code:match("^[A-Z][A-Z]+%$?")
  if not w then return nil end
  local rest = code:sub(#w + 1)
  while true do
    local more = rest:match("^ ([A-Z][A-Z]+)")
    if not more then break end
    w = w .. " " .. more
    rest = rest:sub(#more + 2)
  end
  return w
end

local function ix_rows(tbl, kind)
  for _, body in ipairs(tbl.bodies) do
    for _, row in ipairs(body.body) do
      local cell = row.cells[1]
      local terms = {}
      pandoc.walk_block(pandoc.Div(cell.contents), { Code = function(c)
        local w = ix_word(c.text, kind)
        if w then terms[#terms + 1] = "`" .. w .. "`" end
      end })
      if #terms > 0 and cell.contents[1] and cell.contents[1].content then
        table.insert(cell.contents[1].content, 1,
          pandoc.RawInline("typst", ix_call(table.concat(terms, ";"))))
      end
    end
  end
end

local boxes = { curious = true, try = true, careful = true }

function Div(el)
  if el.classes:includes("ixrows") then
    for _, b in ipairs(el.content) do
      if b.t == "Table" then ix_rows(b, el.attributes.kind or "basic") end
    end
    return el.content
  end
  for _, c in ipairs(el.classes) do
    if boxes[c] then
      local out = { pandoc.RawBlock("typst", "#" .. c .. "[") }
      for _, b in ipairs(el.content) do out[#out + 1] = b end
      out[#out + 1] = pandoc.RawBlock("typst", "]")
      return out
    end
  end
end

function Span(el)
  if el.classes:includes("ix") then
    local out = { pandoc.RawInline("typst", ix_call(el.attributes.t or pandoc.utils.stringify(el.content))) }
    for _, i in ipairs(el.content) do out[#out + 1] = i end
    return out
  end
  if el.classes:includes("key") then
    local out = { pandoc.RawInline("typst", "#key[") }
    for _, i in ipairs(el.content) do out[#out + 1] = i end
    out[#out + 1] = pandoc.RawInline("typst", "]")
    return out
  end
end

-- Column headings: #th[...] (a table without headings has an empty head and is left alone).
function Table(el)
  for _, row in ipairs(el.head.rows) do
    for _, cell in ipairs(row.cells) do
      for _, blk in ipairs(cell.contents) do
        if blk.content then
          table.insert(blk.content, 1, pandoc.RawInline("typst", "#th["))
          table.insert(blk.content, pandoc.RawInline("typst", "]"))
        end
      end
    end
  end
  return el
end

function Image(el)
  el.src = "/build/" .. el.src
  return el
end
