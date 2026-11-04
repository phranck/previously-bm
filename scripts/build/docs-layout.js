/**
 * @file Hands the width of the pages' sidebar to their stylesheet
 * (scripts/build/docs.css) as --side-nav-width, so the logo and the name
 * stand centered above the sidebar and the menu begins after it, however wide
 * the sidebar is dragged. Doxygen's navtree.js sets that width, from a cookie
 * when a page opens and while the sidebar is dragged. What can be seen of the
 * sidebar is its tree, because Doxygen lays the handle the sidebar is dragged
 * by over the tree's right edge, so the tree is what is measured.
 * scripts/build/docs.py loads this script on every page.
 */

/** The custom property docs.css sizes the title area with. */
const SIDEBAR_WIDTH_PROPERTY = "--side-nav-width";

/** The id of the tree Doxygen writes into every page's sidebar. */
const TREE_ID = "nav-tree";

/**
 * Follows the width of the sidebar's tree from now on, writing each new width
 * onto the page's root element. A page without a tree is left as it is.
 */
function followSidebarWidth() {
  const tree = document.getElementById(TREE_ID);
  if (!tree) return;
  new ResizeObserver(() => {
    document.documentElement.style.setProperty(SIDEBAR_WIDTH_PROPERTY, `${tree.offsetWidth}px`);
  }).observe(tree);
}

document.addEventListener("DOMContentLoaded", followSidebarWidth);
