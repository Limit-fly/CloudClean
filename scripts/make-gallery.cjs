// SPDX-License-Identifier: GPL-3.0-only
// Run after GUI tests with CLOUDCLEAN_CAPTURE_TESTS=1. No browser network requests.
const fs = require("node:fs");
const path = require("node:path");
process.chdir(path.join(__dirname, ".."));
function embed(file) {
    const mime = file.endsWith(".jpg") ? "jpeg" : "png";
    return "data:image/"+mime+";base64,"+fs.readFileSync(file).toString("base64");
}
const names=["晴海扬帆","落日灯塔","樱风忍里","月下疾影","悬城信标","赤沙车队","青岚洞府","月照莲池"];
const scenes=names.map((name,i)=>({
    name, group:["海上冒险","忍者物语","废土科幻","山海修仙"][i>>1],
    photo:embed("assets/scenes/"+(4+i)+".jpg"),
    sheet:embed("build/gallery15/motion-"+(4+i)+".png"),
    app:embed("build/gallery15/window-"+(4+i)+".jpg")
}));
const html=fs.readFileSync("scripts/gallery.html","utf8")
    .replace("/*SCENES*/",()=>JSON.stringify(scenes));
fs.mkdirSync("dist",{recursive:true});
fs.writeFileSync("dist/CloudClean-Motion.html",html);
