.pragma library

function render(html, unit, blue, light, width, heights) {
    const background = light ? "#e1f2fc" : "#203846"
    const css = "<style>" +
        "a {color:" + blue + ";}" +
        "p,li {margin-bottom:12px;}" +
        "blockquote {margin-left:18px; margin-right:12px; font-style:italic;}" +
        "pre,code {font-family:monospace; white-space:pre-wrap; font-size:" + Math.round(unit * .875) + "px;}" +
        "pre,code,th {background-color:" + background + ";}" +
        "h1,h2,h3,h4 {font-weight:500; margin-top:18px; margin-bottom:8px;}" +
        "h1 {font-size:" + Math.round(unit * 2) + "px;}" +
        "h2 {font-size:" + Math.round(unit * 1.75) + "px;}" +
        "h3 {font-size:" + Math.round(unit * 1.5) + "px;}</style>"
    let i = 0
    return css + html.replace(/<img src='qrc:\/icons\/inline-box.svg'>/g,
        () => "<img src='qrc:/icons/inline-box.svg' width='" + width + "' height='" + heights[i++] + "'>")
        .replace(/<table>/g, "<table cellspacing='1' cellpadding='6'>")
}
