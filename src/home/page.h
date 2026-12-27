#pragma once
#include <Arduino.h>

// Network names come from strangers' routers, so never put them in a page unescaped.
inline String escapeHtml(const String &text) {
  String out;
  for (const char c : text) {
    switch (c) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      case '\'': out += "&#39;"; break;
      default: out += c;
    }
  }
  return out;
}

inline String page(const String &body, bool refresh = false) {
  return String("<!doctype html><html lang=en><meta charset=utf-8>"
                "<meta name=viewport content='width=device-width,initial-scale=1'>") +
         (refresh ? "<meta http-equiv=refresh content=30>" : "") +
         "<title>" PRODUCT_NAME "</title><style>"
         "body{font:18px system-ui,sans-serif;max-width:26rem;margin:2rem auto;padding:0 1rem;"
         "background:#fbf6ec;color:#33291f}h1{font-size:1.4rem}"
         ".big{font-size:5rem;font-weight:600;margin:1rem 0 0}"
         "label{display:block;margin:1rem 0 .3rem}"
         "input,select,button{font:inherit;width:100%;box-sizing:border-box;padding:.7rem;"
         "border:1px solid #8a7a66;border-radius:.5rem;background:#fff;color:inherit}"
         "button{margin-top:1.2rem;background:#a8431f;color:#fff;border:0}"
         "button.plain{background:#fff;color:#33291f;border:1px solid #8a7a66}"
         ".warn{background:#ffe3d3;padding:.8rem;border-radius:.5rem}a{color:#8a3517}"
         "</style><h1>" PRODUCT_NAME "</h1>" + body + "</html>";
}
